#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Minimal blocking HTTP/1.0 GET over plain TCP for package redirects (servers set
// IpDrv.HTTPDownload.RedirectToURL). Follows up to three redirects. No TLS.
// Returns true and the body on status 200; otherwise false and a message in error.
bool HttpGet(const std::string& url, std::vector<uint8_t>& body, std::string& error, int timeoutSeconds = 30);
