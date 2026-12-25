#include "util/JsonConfigurationProfile.H"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#ifndef _WIN32
#include <unistd.h>
#endif

using JsonConfigurationProfile::DataServer;
using JsonConfigurationProfile::Profile;

static bool check(bool ok, const char* what)
{
  std::cout << (ok ? "PASS " : "FAIL ") << what << '\n';
  return ok;
}

// A file with one machine, as somebody could write it by hand.
static bool loads(const std::string& path, const std::string& name,
                  const std::string& host, const std::string& frontend)
{
  {
    std::ofstream out(path.c_str(), std::ios::binary);
    out << "{\"format\":\"ecce-configuration\",\"version\":3,\"dataServers\":[],"
           "\"computeResources\":[{\"name\":\"" << name << "\",\"host\":\"" << host
        << "\",\"vendor\":\"\",\"model\":\"\",\"processor\":\"\","
           "\"processors\":64,\"nodes\":1,\"allocationAccounts\":0,"
           "\"queueManager\":\"None\",\"queues\":[],\"settings\":[";
    if (!frontend.empty())
      out << "{\"name\":\"frontendMachine\",\"value\":\"" << frontend << "\"}";
    out << "],\"codes\":[]}],\"jobCreationCodes\":[]}\n";
  }
  Profile p;
  std::string error;
  return JsonConfigurationProfile::load(path, p, error);
}

static bool machineAddresses(const std::string& path)
{
  bool ok = true;
  const std::string good = "cluster.example.edu";
  const char* const hosts[] = { "cluster.example.edu", "node_1", "192.0.2.7",
                                "2001:db8::7" };
  for (const char* h : hosts)
    ok &= check(loads(path, "cluster", h, h), (std::string("host taken: ") + h).c_str());
  const char* const notHosts[] = { "-oX=y", "-f", "a b", "a;b", "$(a)", "a`b`",
                                   "user@host", ".hidden", "a,b" };
  for (const char* h : notHosts) {
    ok &= check(!loads(path, "cluster", h, ""), (std::string("host refused: ") + h).c_str());
    ok &= check(!loads(path, "cluster", good, h),
                (std::string("front end refused: ") + h).c_str());
  }
  char own[256] = "localhost";
#ifndef _WIN32
  gethostname(own, sizeof(own) - 1);
#endif
  const std::string here[] = { "localhost", "LocalHost", "localhost.", "localhost.localdomain",
    "127.0.0.1", "127.1", "127.8.8.8", "0", "2130706433", "0x7f.1", "::1", "0:0:0:0:0:0:0:1",
    "::ffff:127.0.0.1", "system", own, std::string(own) + ".example.edu" };
  for (const std::string& h : here)
    ok &= check(!loads(path, "cluster", h, ""), ("this computer refused: " + h).c_str());
  ok &= check(!loads(path, "cluster", good, "localhost"), "front end here refused");
  const char* const names[] = { "a b", "a|b", "a:b", ".*", "-a", "..", "a*", "localhost",
                                "LOCALHOST" };
  for (const char* n : names)
    ok &= check(!loads(path, n, good, ""), (std::string("name refused: ") + n).c_str());
  ok &= check(loads(path, "Cluster_2.north-1", good, ""), "name taken");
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
              "write version 3 profile");
  std::ifstream saved(path.c_str(), std::ios::binary);
  std::ostringstream contents;
  contents << saved.rdbuf();
  const std::string json = contents.str();
  ok &= check(json.find("\"version\": 3") != std::string::npos &&
              json.find("\"username\":\"courseuser\"") != std::string::npos,
              "export contains server username");
  ok &= check(json.find("password") == std::string::npos,
              "export contains no password field");

  Profile loaded;
  error.clear();
  ok &= check(JsonConfigurationProfile::load(path, loaded, error) &&
              loaded.version == 3 && loaded.dataServers.size() == 1 &&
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
              old.computeResources[0].vendor == "Unspecified" &&
              old.computeResources[0].model == "Unspecified" &&
              old.computeResources[0].processor == "Unspecified",
              "version 2 profiles load with blank machine descriptors");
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
  ok &= machineAddresses(oldPath);
  std::remove(path.c_str());
  std::remove(oldPath.c_str());
  return ok ? 0 : 1;
}
