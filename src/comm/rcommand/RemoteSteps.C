#include "comm/RemoteSteps.H"

#include <cstdio>
#include <cstdlib>
#include <random>

std::string RemoteSteps::randomWord()
{
  std::random_device rd;
  std::string w;
  for (int i = 0; i < 4; i++) {
    char b[16];
    snprintf(b, sizeof b, "%08x", (unsigned)rd());
    w += b;
  }
  return w;
}

RemoteSteps::RemoteSteps() : p_word(randomWord()) {}

int RemoteSteps::add(const std::string& script, bool needed)
{
  Step s = { script, needed, -1, "" };
  p_steps.push_back(s);
  return (int)p_steps.size() - 1;
}

std::string RemoteSteps::script() const
{
  // The first line cuts off what the login itself printed.
  std::string s = "printf '\\n%s begin\\n' " + p_word + "\n";
  for (size_t i = 0; i < p_steps.size(); i++) {
    s += "(\n" + p_steps[i].script + "\n)\necce_s=$?\n"
         "printf '\\n%s %s %s\\n' " + p_word + " " + std::to_string(i) +
         " \"$ecce_s\"\n";
    if (p_steps[i].needed)
      s += "[ \"$ecce_s\" -eq 0 ] || { printf '%s end\\n' " + p_word +
           "; exit 0; }\n";
  }
  return s + "printf '%s end\\n' " + p_word + "\nexit 0\n";
}

bool RemoteSteps::read(const std::string& output)
{
  for (size_t i = 0; i < p_steps.size(); i++) {
    p_steps[i].status = -1;
    p_steps[i].text.clear();
  }
  std::string t;
  for (size_t i = 0; i < output.size(); i++)
    if (output[i] != '\r') t += output[i];

  std::string mark = "\n" + p_word + " begin\n";
  size_t pos = t.find(mark);
  if (pos == std::string::npos) return false;
  pos += mark.size();
  const std::string end = p_word + " end\n";
  for (size_t i = 0; i < p_steps.size(); i++) {
    if (t.compare(pos, end.size(), end) == 0) return true;
    mark = "\n" + p_word + " " + std::to_string(i) + " ";
    const size_t m = t.find(mark, pos ? pos - 1 : 0);
    const size_t nl = m == std::string::npos ? m : t.find('\n', m + mark.size());
    if (nl == std::string::npos) return false;
    p_steps[i].text = m > pos ? t.substr(pos, m - pos) : "";
    p_steps[i].status = atoi(t.c_str() + m + mark.size());
    pos = nl + 1;
  }
  return t.compare(pos, end.size(), end) == 0;
}

int RemoteSteps::status(int step) const
{
  return step < 0 || step >= (int)p_steps.size() ? -1 : p_steps[step].status;
}

std::string RemoteSteps::text(int step) const
{
  if (step < 0 || step >= (int)p_steps.size()) return "";
  std::string t = p_steps[step].text;
  while (!t.empty() && t[t.size()-1] == '\n') t.erase(t.size()-1);
  return t;
}
