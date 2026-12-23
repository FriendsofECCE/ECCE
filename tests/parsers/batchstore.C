// PropBatch and PropEntryReader as eccejobstore uses them, with real script
// runs: one that fails on a block, one that prints broken entries (#545).
// Built and run by batch_test.py:  batchstore <empty folder>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "comm/PropBatch.H"
#include "dsm/PropEntryReader.H"
using namespace std;

static int fails = 0;
static void check(const string& what, const string& got, const string& want)
{
  cout << (got == want ? "ok    " : "FAIL  ") << what;
  if (got != want) cout << ": " << got << " instead of " << want;
  cout << endl;
  fails += got != want;
}

int main(int, char** argv)
{
  const string dir = argv[1], in = dir + "/in", out = dir + "/out";
  int runs = 0, loud = 0;
  string stored;
  auto script = [&](const string& data, int, bool quiet) {
    ofstream(in) << data;
    runs++;
    if (system(("sh -c 'grep -q bad && exit 1; sed \"s/^/key: /\" <\"$0\"' \"" +
                in + "\" <\"" + in + "\" >\"" + out + "\"").c_str())) {
      loud += !quiet;
      return false;
    }
    ifstream result(out);
    PropEntryReader entries(result);
    string name, text;
    while (entries.next(name, text)) stored += name + " ";
    return true;
  };
  auto run = [&](const vector<string>& blocks) {
    PropBatch batch;
    for (size_t i = 0; i < blocks.size(); i++) batch.add(i + 1, blocks[i] + "\n");
    runs = loud = 0;
    stored = "";
    string lost;
    for (int n : batch.store(script)) lost += to_string(n) + " ";
    return stored + "| lost " + lost + "| runs " + to_string(runs) +
           " logged " + to_string(loud);
  };
  check("all good", run({"a", "b", "c"}), "a b c | lost | runs 1 logged 0");
  check("one block fails", run({"a", "b\nbad", "c", "d"}),
        "a c d | lost 2 | runs 5 logged 1");
  check("a single block fails", run({"bad"}), "| lost 1 | runs 1 logged 1");
  run(vector<string>(30, "bad"));
  check("log lines when all fail", to_string(loud), "20");

  istringstream text("noise\nkey: A\nsize:\n1\nvalues:\n1\nEND\n"
                     "key: BROKEN\nEND\nkey:\nsize:\n"
                     "key: CUT\nsize:\n1\n  key: B\nsize:\n1\nvalues:\n2\nEND");
  PropEntryReader entries(text);
  string name, body, all;
  while (entries.next(name, body)) all += name + "=" + to_string(body.size()) + " ";
  check("entries", all, "A=22 BROKEN=4 =6 CUT=8 B=22 ");
  return fails ? 1 : 0;
}
