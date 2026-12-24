package org.ut99se.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Game library: import UE1 games (folder or ZIP) and launch them with SurrealEngine.
 * Several installs can live side by side (UT 436, UT 469, Unreal Gold, ...).
 */
public class LauncherActivity extends Activity {

    private static final int REQUEST_FOLDER = 1;
    private static final int REQUEST_ZIP = 2;

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());

    private EnginePaths paths;
    private Settings settings;
    /** The game of the last server join, to join again after a password request. */
    private GameInstall lastJoinGame;
    private boolean joinAsSpectator;
    private LinearLayout gameList;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        paths = new EnginePaths(this);
        settings = new Settings(this);
        try {
            paths.prepare(this);
        } catch (IOException e) {
            showMessage("Error", "No se pudo preparar el almacenamiento: " + e.getMessage());
        }
        setContentView(buildLayout());
    }

    @Override
    protected void onResume() {
        super.onResume();
        refreshList();
        showLastEngineError();
        askPasswordIfRequested();
    }

    @Override
    protected void onDestroy() {
        worker.shutdownNow();
        super.onDestroy();
    }

    // ---------------------------------------------------------------- UI

    private View buildLayout() {
        int pad = dp(16);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(pad, pad, pad, pad);
        // Android 15+ draws apps edge to edge: keep the content clear of the status and navigation bars
        root.setOnApplyWindowInsetsListener((v, insets) -> {
            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.R) {
                android.graphics.Insets bars = insets.getInsets(android.view.WindowInsets.Type.systemBars() | android.view.WindowInsets.Type.displayCutout());
                v.setPadding(pad + bars.left, pad + bars.top, pad + bars.right, pad + bars.bottom);
            }
            return insets;
        });
        root.setBackgroundColor(Color.rgb(18, 18, 22));

        TextView title = new TextView(this);
        title.setText("UT99 SE");
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        root.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText("Unreal Tournament y Unreal Gold con SurrealEngine. Importa tus propios datos del juego.");
        subtitle.setTextColor(Color.LTGRAY);
        subtitle.setPadding(0, dp(4), 0, dp(12));
        root.addView(subtitle);

        LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        Button importFolder = new Button(this);
        importFolder.setText("Importar carpeta");
        importFolder.setOnClickListener(v -> pickFolder());
        Button importZip = new Button(this);
        importZip.setText("Importar ZIP");
        importZip.setOnClickListener(v -> pickZip());
        buttons.addView(importFolder, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        buttons.addView(importZip, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        root.addView(buttons);

        TextView hint = new TextView(this);
        hint.setText("También puedes copiar una carpeta del juego a:\n" + paths.library.getAbsolutePath());
        hint.setTextColor(Color.GRAY);
        hint.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        hint.setPadding(0, dp(8), 0, dp(8));
        root.addView(hint);

        LinearLayout prefsRow = new LinearLayout(this);
        prefsRow.setOrientation(LinearLayout.HORIZONTAL);
        Button uiScale = new Button(this);
        uiScale.setText("Tamaño de interfaz: " + settings.uiScaleLabel());
        uiScale.setOnClickListener(v -> new AlertDialog.Builder(this)
                .setTitle("Tamaño de interfaz")
                .setSingleChoiceItems(Settings.UI_SCALE_LABELS, indexOf(Settings.UI_SCALE_VALUES, settings.uiScale()), (d, which) -> {
                    settings.setUiScale(Settings.UI_SCALE_VALUES[which]);
                    uiScale.setText("Tamaño de interfaz: " + settings.uiScaleLabel());
                    d.dismiss();
                })
                .show());
        Button opacity = new Button(this);
        opacity.setText("Controles: " + settings.overlayOpacity() + "%");
        opacity.setOnClickListener(v -> new AlertDialog.Builder(this)
                .setTitle("Opacidad de los controles táctiles")
                .setSingleChoiceItems(Settings.OVERLAY_OPACITY_LABELS, indexOf(Settings.OVERLAY_OPACITY_VALUES, settings.overlayOpacity()), (d, which) -> {
                    settings.setOverlayOpacity(Settings.OVERLAY_OPACITY_VALUES[which]);
                    opacity.setText("Controles: " + settings.overlayOpacity() + "%");
                    d.dismiss();
                })
                .show());
        prefsRow.addView(uiScale, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        prefsRow.addView(opacity, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        root.addView(prefsRow);

        Button gamepad = new Button(this);
        gamepad.setText(settings.gamepadLabel());
        gamepad.setOnClickListener(v -> askGamepadSettings(gamepad));
        root.addView(gamepad);

        ScrollView scroll = new ScrollView(this);
        gameList = new LinearLayout(this);
        gameList.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(gameList);
        root.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        return root;
    }

    private void refreshList() {
        gameList.removeAllViews();
        List<GameInstall> games = GameInstall.scan(paths.library);
        if (games.isEmpty()) {
            TextView empty = new TextView(this);
            empty.setText("Todavía no hay juegos importados.");
            empty.setTextColor(Color.LTGRAY);
            empty.setPadding(0, dp(24), 0, 0);
            empty.setGravity(Gravity.CENTER_HORIZONTAL);
            gameList.addView(empty);
            return;
        }
        for (GameInstall game : games) {
            gameList.addView(buildGameCard(game));
        }
    }

    private View buildGameCard(GameInstall game) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(12), dp(12), dp(12), dp(12));
        card.setBackgroundColor(Color.rgb(34, 34, 42));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.setMargins(0, dp(6), 0, dp(6));
        card.setLayoutParams(lp);

        File folder = game.root.getParentFile() != null && !game.root.getParentFile().equals(paths.library)
                ? game.root.getParentFile() : game.root;

        TextView name = new TextView(this);
        name.setText(folder.getName());
        name.setTextColor(Color.WHITE);
        name.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        name.setTypeface(Typeface.DEFAULT_BOLD);
        card.addView(name);

        TextView info = new TextView(this);
        info.setText(game.describe());
        info.setTextColor(game.isPlayable() ? Color.LTGRAY : Color.rgb(255, 180, 120));
        info.setPadding(0, dp(4), 0, dp(8));
        card.addView(info);

        LinearLayout actions = new LinearLayout(this);
        Button play = new Button(this);
        play.setText("Jugar");
        play.setEnabled(game.isPlayable());
        play.setOnClickListener(v -> launch(game));
        Button delete = new Button(this);
        delete.setText("Eliminar");
        delete.setOnClickListener(v -> confirmDelete(folder));
        Button connect = new Button(this);
        connect.setText("Conectar");
        connect.setEnabled(game.canJoinServers());
        connect.setOnClickListener(v -> askServer(game));
        actions.addView(play);
        if (game.title.startsWith("Unreal Tournament")) actions.addView(connect);
        actions.addView(delete);
        card.addView(actions);
        return card;
    }

    // ---------------------------------------------------------------- launch

    private void launch(GameInstall game) {
        launch(game, null);
    }

    /** Asks for a server address and a player name, then joins that server. */
    private void askServer(GameInstall game) {
        LinearLayout form = new LinearLayout(this);
        form.setOrientation(LinearLayout.VERTICAL);
        form.setPadding(dp(24), dp(8), dp(24), 0);
        EditText address = new EditText(this);
        address.setHint("IP o nombre:puerto (p. ej. 192.168.1.10:7777)");
        address.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        address.setSingleLine(true);
        address.setText(settings.server());
        EditText name = new EditText(this);
        name.setHint("Tu nombre (vacío: el de User.ini)");
        name.setSingleLine(true);
        name.setText(settings.playerName());
        CheckBox spectator = new CheckBox(this);
        spectator.setText("Entrar como espectador");
        spectator.setChecked(joinAsSpectator);
        LinearLayout search = new LinearLayout(this);
        search.setOrientation(LinearLayout.HORIZONTAL);
        Button lan = new Button(this);
        lan.setText("Buscar en LAN");
        Button internet = new Button(this);
        internet.setText("Internet");
        search.addView(lan, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        search.addView(internet, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        form.addView(address);
        form.addView(name);
        form.addView(spectator);
        form.addView(search);
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("Conectar a un servidor")
                .setMessage(game.isUT400()
                        ? "Con los datos de UT 400 solo se puede entrar a servidores 400 (los de 432 en adelante piden los paquetes de su versión)."
                        : "Servidores de UT99 436, 451 y 469. Los paquetes que falten se descargan del servidor.")
                .setView(form)
                .setPositiveButton("Conectar", (d, which) -> {
                    String server = address.getText().toString().trim();
                    settings.setPlayerName(cleanPlayerName(name.getText().toString()));
                    joinAsSpectator = spectator.isChecked();
                    if (server.isEmpty() || server.contains(" ") || server.contains("?")) {
                        showMessage("Dirección no válida", "Escribe la dirección del servidor como IP:puerto, por ejemplo 192.168.1.10:7777.");
                        return;
                    }
                    joinServer(game, server);
                })
                .setNegativeButton("Cancelar", null)
                .create();
        View.OnClickListener browse = v -> {
            settings.setPlayerName(cleanPlayerName(name.getText().toString()));
            joinAsSpectator = spectator.isChecked();
            dialog.dismiss();
            if (v == lan) browseLan(game);
            else browseInternet(game);
        };
        lan.setOnClickListener(browse);
        internet.setOnClickListener(browse);
        dialog.show();
    }

    /** Joins a server with the saved name, the spectator choice and the password saved for it. */
    private void joinServer(GameInstall game, String server) {
        settings.setServer(server);
        lastJoinGame = game;
        String url = server;
        String player = settings.playerName();
        if (!player.isEmpty()) url += "?Name=" + player;
        if (joinAsSpectator) url += "?OverrideClass=Botpack.CHSpectator";
        String password = settings.password(server);
        if (!password.isEmpty()) url += "?Password=" + password;
        launch(game, url);
    }

    /** The engine came back because the server wants a password: ask for it and join again. */
    private void askPasswordIfRequested() {
        if (!paths.passwordFile.isFile()) return;
        String[] request = readText(paths.passwordFile, 1000).split("\n");
        //noinspection ResultOfMethodCallIgnored
        paths.passwordFile.delete();
        if (request.length < 2) return;
        String code = request[0].trim();
        String server = request[1].trim();
        GameInstall game = lastJoinGame;
        if (game == null) {
            for (GameInstall g : GameInstall.scan(paths.library)) if (g.canJoinServers()) { game = g; break; }
        }
        if (game == null) return;
        final GameInstall target = game;
        EditText password = new EditText(this);
        password.setSingleLine(true); // before the input type: it would undo the password masking
        password.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        password.setHint("Contraseña");
        LinearLayout form = new LinearLayout(this);
        form.setPadding(dp(24), dp(8), dp(24), 0);
        form.addView(password, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        new AlertDialog.Builder(this)
                .setTitle("Contraseña del servidor")
                .setMessage(("WRONGPW".equals(code) ? "La contraseña no es correcta. " : "") + "El servidor " + server + " pide una contraseña para entrar.")
                .setView(form)
                .setPositiveButton("Entrar", (d, which) -> {
                    String value = password.getText().toString().replace("?", "").replace(" ", "");
                    settings.setPassword(server, value);
                    joinServer(target, server);
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    /** Lists the servers the master servers know and joins the one the player picks. */
    private void browseInternet(GameInstall game) {
        AlertDialog searching = new AlertDialog.Builder(this)
                .setTitle("Servidores de Internet")
                .setMessage("Pidiendo la lista a los servidores maestros…")
                .setCancelable(false)
                .show();
        worker.execute(() -> {
            InternetBrowser.Result result;
            try {
                result = InternetBrowser.scan(message -> main.post(() -> searching.setMessage(message)));
            } catch (InterruptedException e) {
                return;
            }
            final InternetBrowser.Result found = result;
            main.post(() -> {
                searching.dismiss();
                if (found.mastersAnswered == 0) {
                    showMessage("Servidores de Internet", "Ningún servidor maestro respondió. Revisa la conexión a Internet.");
                    return;
                }
                showServerList(game, found);
            });
        });
    }

    private void showServerList(GameInstall game, InternetBrowser.Result found) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(16), dp(4), dp(16), 0);
        TextView status = new TextView(this);
        CheckBox compatibleOnly = new CheckBox(this);
        compatibleOnly.setText(game.isUT400() ? "Solo versiones compatibles (400)" : "Solo versiones compatibles (436, 451 y 469)");
        compatibleOnly.setChecked(true);
        CheckBox withPlayers = new CheckBox(this);
        withPlayers.setText("Solo con jugadores");
        ListView list = new ListView(this);
        ArrayAdapter<String> adapter = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1);
        list.setAdapter(adapter);
        List<LanBrowser.Server> shown = new java.util.ArrayList<>();
        Runnable refresh = () -> {
            shown.clear();
            adapter.clear();
            for (LanBrowser.Server server : found.servers) {
                if (compatibleOnly.isChecked() && !server.compatible(game.isUT400())) continue;
                if (withPlayers.isChecked() && server.players == 0) continue;
                shown.add(server);
                adapter.add(describe(server));
            }
            adapter.notifyDataSetChanged();
            status.setText(shown.size() + " servidores, ordenados por ping (" + found.servers.size() + " respondieron de "
                    + found.listed + " en la lista de " + found.mastersAnswered + " servidores maestros).");
        };
        compatibleOnly.setOnCheckedChangeListener((v, checked) -> refresh.run());
        withPlayers.setOnCheckedChangeListener((v, checked) -> refresh.run());
        box.addView(status);
        box.addView(compatibleOnly);
        box.addView(withPlayers);
        box.addView(list, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(360)));
        refresh.run();
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("Servidores de Internet")
                .setView(box)
                .setNegativeButton("Cerrar", null)
                .show();
        list.setOnItemClickListener((parent, view, position, id) -> {
            dialog.dismiss();
            joinServer(game, shown.get(position).address());
        });
    }

    private static String describe(LanBrowser.Server server) {
        StringBuilder line = new StringBuilder();
        line.append(server.name.isEmpty() ? server.address() : server.name);
        line.append("\n").append(server.map);
        if (!server.gameType.isEmpty()) line.append(" · ").append(server.gameType);
        line.append(" · ").append(server.players).append("/").append(server.maxPlayers);
        if (server.pingMs != Long.MAX_VALUE) line.append(" · ").append(server.pingMs).append(" ms");
        if (!server.version.isEmpty()) line.append(" · v").append(server.version);
        line.append("\n").append(server.address());
        return line.toString();
    }

    /** Looks for servers on the local network and joins the one the player picks. */
    private void browseLan(GameInstall game) {
        AlertDialog searching = new AlertDialog.Builder(this)
                .setTitle("Red local")
                .setMessage("Buscando servidores de UT…")
                .setCancelable(false)
                .show();
        worker.execute(() -> {
            List<LanBrowser.Server> servers;
            String error = null;
            try {
                servers = LanBrowser.scan(1500);
            } catch (IOException e) {
                servers = java.util.Collections.emptyList();
                error = e.getMessage();
            }
            final List<LanBrowser.Server> result = servers;
            final String failure = error;
            main.post(() -> {
                searching.dismiss();
                if (result.isEmpty()) {
                    showMessage("Red local", failure != null
                            ? "No se pudo buscar: " + failure
                            : "No se encontró ningún servidor. El teléfono tiene que estar en la misma red Wi-Fi que el servidor.");
                    return;
                }
                String[] items = new String[result.size()];
                for (int i = 0; i < items.length; i++) items[i] = describe(result.get(i));
                new AlertDialog.Builder(this)
                        .setTitle("Servidores en la red local")
                        .setItems(items, (d, which) -> joinServer(game, result.get(which).address()))
                        .setNegativeButton("Cancelar", null)
                        .show();
            });
        });
    }

    /** Names travel in the login URL: no spaces or URL separators, at most 20 characters like UT. */
    private static String cleanPlayerName(String text) {
        StringBuilder out = new StringBuilder();
        for (char c : text.trim().toCharArray()) {
            if (c == ' ') out.append('_');
            else if (c > ' ' && c != '?' && c != '=' && c != '#' && c != '"' && c != '/') out.append(c);
            if (out.length() == 20) break;
        }
        return out.toString();
    }

    /** Gamepad look speed and deadzone, as two sliders. */
    private void askGamepadSettings(Button button) {
        LinearLayout form = new LinearLayout(this);
        form.setOrientation(LinearLayout.VERTICAL);
        form.setPadding(dp(20), dp(8), dp(20), 0);
        TextView lookLabel = new TextView(this);
        android.widget.SeekBar look = new android.widget.SeekBar(this);
        look.setMax(25); // 0.5x .. 3.0x in tenths
        look.setProgress(settings.gamepadLookSpeed() - 5);
        TextView zoneLabel = new TextView(this);
        android.widget.SeekBar zone = new android.widget.SeekBar(this);
        zone.setMax(40); // 5% .. 45%
        zone.setProgress(settings.gamepadDeadzone() - 5);
        Runnable labels = () -> {
            lookLabel.setText(String.format(java.util.Locale.ROOT, "Velocidad de la vista (stick derecho): %.1fx", (look.getProgress() + 5) / 10f));
            zoneLabel.setText("Zona muerta de los sticks: " + (zone.getProgress() + 5) + "%");
        };
        android.widget.SeekBar.OnSeekBarChangeListener update = new android.widget.SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(android.widget.SeekBar s, int p, boolean user) { labels.run(); }
            @Override public void onStartTrackingTouch(android.widget.SeekBar s) {}
            @Override public void onStopTrackingTouch(android.widget.SeekBar s) {}
        };
        look.setOnSeekBarChangeListener(update);
        zone.setOnSeekBarChangeListener(update);
        labels.run();
        TextView note = new TextView(this);
        note.setText("Botones: RT disparo, LT disparo alterno, A saltar, B agacharse, RB/LB arma siguiente/anterior, "
                + "X usar objeto, Y chat, Select marcador, Start menú. Se escriben en el User.ini de cada juego "
                + "solo donde no los cambiaste tú.");
        note.setTextColor(Color.GRAY);
        note.setPadding(0, dp(12), 0, 0);
        form.addView(lookLabel);
        form.addView(look);
        form.addView(zoneLabel);
        form.addView(zone);
        form.addView(note);
        new AlertDialog.Builder(this)
                .setTitle("Gamepad")
                .setView(form)
                .setPositiveButton("Guardar", (d, which) -> {
                    settings.setGamepadLookSpeed(look.getProgress() + 5);
                    settings.setGamepadDeadzone(zone.getProgress() + 5);
                    button.setText(settings.gamepadLabel());
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    /** The gamepad bindings, once per game (later changes in the game's own menus stay). */
    private void applyGamepadProfile(GameInstall game) {
        String key = game.root.getAbsolutePath();
        if (settings.gamepadProfileApplied(key)) return;
        try {
            int changed = GamepadProfile.apply(game.root);
            if (changed >= 0) {
                settings.setGamepadProfileApplied(key);
                android.util.Log.i("UT99SE", "Gamepad bindings: " + changed + " written to " + key + "/System (SE-User.ini, User.ini)");
            }
        } catch (java.io.IOException e) {
            android.util.Log.w("UT99SE", "Could not write the gamepad bindings", e);
        }
    }

    private void launch(GameInstall game, String url) {
        applyGamepadProfile(game);
        //noinspection ResultOfMethodCallIgnored
        paths.errorFile.delete();
        //noinspection ResultOfMethodCallIgnored
        paths.passwordFile.delete();
        Intent intent = new Intent(this, GameActivity.class);
        if (url != null) intent.putExtra(GameActivity.EXTRA_URL, url);
        intent.putExtra(GameActivity.EXTRA_GAME_DIR, game.root.getAbsolutePath());
        intent.putExtra(GameActivity.EXTRA_UI_SCALE, settings.uiScale());
        intent.putExtra(GameActivity.EXTRA_OVERLAY_OPACITY, settings.overlayOpacity());
        intent.putExtra(GameActivity.EXTRA_GAMEPAD_LOOK, settings.gamepadLookSpeed());
        intent.putExtra(GameActivity.EXTRA_GAMEPAD_DEADZONE, settings.gamepadDeadzone());
        startActivity(intent);
    }

    private void showLastEngineError() {
        if (!paths.errorFile.isFile()) return;
        String error = readText(paths.errorFile, 4000);
        String log = tail(readText(new File(paths.errorFile.getPath() + ".log"), 200_000), 40);
        //noinspection ResultOfMethodCallIgnored
        paths.errorFile.delete();
        if (error.startsWith("SERVER:")) {
            // The engine closed because the server needs something Android can't run (ACE anti-cheat)
            showMessage("Servidor no compatible", "Este servidor usa el anti-trampas ACE, que necesita módulos nativos de Windows o Linux. No se puede jugar desde Android.\n\n" + error.substring(7));
            return;
        }
        showMessage("El motor se detuvo", error + (log.isEmpty() ? "" : "\n\nÚltimas líneas del log:\n" + log));
    }

    // ---------------------------------------------------------------- import

    private void pickFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        startActivityForResult(intent, REQUEST_FOLDER);
    }

    private void pickZip() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/zip");
        intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/zip", "application/x-zip-compressed", "application/octet-stream" });
        startActivityForResult(intent, REQUEST_ZIP);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        boolean isZip = requestCode == REQUEST_ZIP;
        String label = isZip ? Importer.displayName(getContentResolver(), uri) : uri.getLastPathSegment();
        File target = uniqueFolder(Importer.folderNameFor(label != null ? label : "juego"));
        runImport(uri, isZip, target);
    }

    private void runImport(Uri uri, boolean isZip, File target) {
        TextView status = new TextView(this);
        status.setPadding(dp(24), dp(16), dp(24), dp(16));
        status.setText("Preparando…");
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("Importando " + target.getName())
                .setView(status)
                .setCancelable(false)
                .show();

        worker.execute(() -> {
            String error = null;
            File gameRoot = null;
            try {
                Importer importer = new Importer(getContentResolver(), (file, bytes) -> main.post(() ->
                        status.setText(String.format(Locale.ROOT, "%.1f MB\n%s", bytes / 1048576.0, file))));
                gameRoot = isZip ? importer.importZip(uri, target) : importer.importTree(uri, target);
                if (gameRoot == null) error = "No se encontró la carpeta System dentro de lo importado.";
            } catch (IOException | RuntimeException e) {
                error = e.getMessage();
            }
            final String finalError = error;
            if (finalError != null) Importer.deleteRecursively(target);
            main.post(() -> {
                dialog.dismiss();
                refreshList();
                if (finalError != null) showMessage("No se pudo importar", finalError);
            });
        });
    }

    private File uniqueFolder(String base) {
        File candidate = new File(paths.library, base);
        int n = 2;
        while (candidate.exists()) candidate = new File(paths.library, base + " (" + n++ + ")");
        return candidate;
    }

    private void confirmDelete(File folder) {
        new AlertDialog.Builder(this)
                .setTitle("Eliminar " + folder.getName())
                .setMessage("Se borrará esta copia del juego del almacenamiento de la app.")
                .setPositiveButton("Eliminar", (d, w) -> worker.execute(() -> {
                    Importer.deleteRecursively(folder);
                    main.post(this::refreshList);
                }))
                .setNegativeButton("Cancelar", null)
                .show();
    }

    // ---------------------------------------------------------------- helpers

    private void showMessage(String title, String message) {
        TextView text = new TextView(this);
        text.setText(message);
        text.setTextIsSelectable(true);
        text.setPadding(dp(24), dp(16), dp(24), dp(16));
        ScrollView scroll = new ScrollView(this);
        scroll.addView(text);
        new AlertDialog.Builder(this).setTitle(title).setView(scroll).setPositiveButton("OK", null).show();
    }

    private static String readText(File file, int maxBytes) {
        if (!file.isFile()) return "";
        try (FileInputStream in = new FileInputStream(file)) {
            long skip = Math.max(0, file.length() - maxBytes);
            if (skip > 0 && in.skip(skip) != skip) return "";
            byte[] data = new byte[(int) Math.min(maxBytes, file.length())];
            int read = in.read(data);
            return read > 0 ? new String(data, 0, read, StandardCharsets.UTF_8) : "";
        } catch (IOException e) {
            return "";
        }
    }

    private static String tail(String text, int lines) {
        String[] parts = text.split("\n");
        int from = Math.max(0, parts.length - lines);
        String[] last = new String[parts.length - from];
        System.arraycopy(parts, from, last, 0, last.length);
        return TextUtils.join("\n", last);
    }

    private static int indexOf(String[] values, String value) {
        for (int i = 0; i < values.length; i++) if (values[i].equals(value)) return i;
        return 0;
    }

    private static int indexOf(int[] values, int value) {
        for (int i = 0; i < values.length; i++) if (values[i] == value) return i;
        return 0;
    }

    private int dp(int value) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, value, getResources().getDisplayMetrics()));
    }
}
