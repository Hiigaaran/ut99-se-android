
#include "Precomp.h"
#include "Utils/Exception.h"
#include "Utils/Logger.h"
#include "Utils/CommandLine.h"
#include "GameApp.h"
#include "GameFolder.h"
#include "Engine.h"
#include "UI/WidgetResourceData.h"
#include "UI/ErrorWindow/ErrorWindow.h"
#include "UI/Launcher/LauncherWindow.h"
#include "Utils/File.h"
#include <stdexcept>
#include <iostream>

int GameApp::main(Array<std::string> args)
{
	InitWidgetResources("dark");

	try
	{
		CommandLine cmd(args);
		commandline = &cmd;

		if (ErrorWindow::CheckCrashReporter())
			return 0;

		if (commandline->HasArg("-h", "--help"))
		{
			std::cout << "SurrealEngine [--url=<mapname>] [--engineversion=X] [Path to game folder]\n";
			return 0;
		}

#ifdef __ANDROID__
		// The Android launcher (Java) already chose the game folder and passes it as argument,
		// so skip the desktop launcher window and start the first detected game directly.
		GameFolderSelection::UpdateList();
		if (GameFolderSelection::Games.empty())
			throw std::runtime_error("No supported UE1 game found in the selected folder");
		int selectedGameIndex = 0;
#else
		int selectedGameIndex = LauncherWindow::ExecModal();
#endif
		if (selectedGameIndex >= 0)
		{
			GameLaunchInfo info = GameFolderSelection::GetLaunchInfo(selectedGameIndex);
			Engine engine(info);
			engine.Run();
		}
	}
	catch (const std::exception& e)
	{
#ifdef __ANDROID__
		// Keep the error and the engine log next to the game so the Java launcher can show them.
		std::cout << "Unhandled exception: " << e.what() << std::endl;
		try
		{
			const char* errorFile = std::getenv("SURREAL_ERROR_FILE");
			if (errorFile)
			{
				File::write_all_text(errorFile, e.what());
				Logger::Get()->SaveLogAsPlaintext(std::string(errorFile) + ".log");
			}
		}
		catch (...)
		{
		}
#else
		ErrorWindow::ExecModal(e.what(), Logger::Get()->GetLog());
#endif
	}

	DeinitWidgetResources();
	return 0;
}
