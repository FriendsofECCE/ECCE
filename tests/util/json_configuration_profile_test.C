#include "util/JsonConfigurationProfile.H"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

using JsonConfigurationProfile::DataServer;
using JsonConfigurationProfile::Profile;

static bool check(bool ok, const char* what)
{
  std::cout << (ok ? "PASS " : "FAIL ") << what << '\n';
  return ok;
}

int main(int argc, char** argv)
{
  if (argc == 4 && std::string(argv[1]) == "--rewrite") {
    Profile profile;
    std::string error;
    if (!JsonConfigurationProfile::load(argv[2], profile, error) ||
        !JsonConfigurationProfile::save(argv[3], profile, error)) {
      std::cerr << "FAIL profile rewrite: " << error << '\n';
      return 1;
    }
    std::cout << "PASS C++ profile rewrite\n";
    return 0;
  }
  if (argc != 2) return 2;
  const std::string path = argv[1];
  std::string error;
  Profile source;
  DataServer server;
  server.name = "Course server";
  server.url = "https://ecce.example.edu:8443";
  server.username = "courseuser";
  server.tlsCertificatePem = "-----BEGIN CERTIFICATE-----\ncertificate\n";
  source.dataServers.push_back(server);

  bool ok = true;
  ok &= check(JsonConfigurationProfile::save(path, source, error),
              "write version 4 profile");
  std::ifstream saved(path.c_str(), std::ios::binary);
  std::ostringstream contents;
  contents << saved.rdbuf();
  const std::string json = contents.str();
  ok &= check(json.find("\"version\": 4") != std::string::npos &&
              json.find("\"username\":\"courseuser\"") != std::string::npos,
              "export contains server username");
  ok &= check(json.find("\"vendor\"") == std::string::npos &&
              json.find("\"model\"") == std::string::npos &&
              json.find("\"processor\"") == std::string::npos,
              "export omits machine descriptors");
  ok &= check(json.find("password") == std::string::npos,
              "export contains no password field");

  Profile loaded;
  error.clear();
  ok &= check(JsonConfigurationProfile::load(path, loaded, error) &&
              loaded.version == 4 && loaded.dataServers.size() == 1 &&
              loaded.dataServers[0].username == "courseuser" &&
              loaded.dataServers[0].tlsCertificatePem == server.tlsCertificatePem,
              "import restores username and TLS certificate");

  const std::string oldPath = path + ".v2";
  {
    std::ofstream old(oldPath.c_str(), std::ios::binary);
    old << "{\"format\":\"ecce-configuration\",\"version\":2,"
           "\"dataServers\":[{\"name\":\"Old\","
           "\"url\":\"https://old.example.edu\","
           "\"tlsCertificatePem\":\"\"}],"
           "\"computeResources\":[{\"name\":\"molecule\","
           "\"host\":\"cluster.example.edu\",\"vendor\":\"\","
           "\"model\":\"\",\"processor\":\"\","
           "\"processors\":64,\"nodes\":1,\"allocationAccounts\":0,"
           "\"queueManager\":\"None\",\"queues\":[],\"settings\":[],"
           "\"codes\":[{\"name\":\"NWChem\",\"program\":\"EMSL\","
           "\"modules\":[]}]}],\"jobCreationCodes\":[\"NWChem\"]}\n";
  }
  Profile old;
  error.clear();
  ok &= check(JsonConfigurationProfile::load(oldPath, old, error) &&
              old.version == 2 && old.dataServers.size() == 1 &&
              old.dataServers[0].username.empty() &&
              old.computeResources.size() == 1 &&
              old.computeResources[0].processors == 64,
              "version 2 profiles load and ignore machine descriptors");
  {
    std::ofstream legacy(oldPath.c_str(), std::ios::binary);
    legacy << "{\"format\":\"ecce-configuration\",\"version\":1,"
              "\"dataServers\":[],\"computeResources\":[{\"name\":\"legacy\","
              "\"host\":\"cluster.example.edu\",\"codes\":[]}],\"jobCreationCodes\":[]}\n";
  }
  error.clear();
  ok &= check(JsonConfigurationProfile::load(oldPath, old, error) &&
              old.version == 1 && old.computeResources.size() == 1,
              "version 1 code override profiles still load");
  std::remove(path.c_str());
  std::remove(oldPath.c_str());
  return ok ? 0 : 1;
}
