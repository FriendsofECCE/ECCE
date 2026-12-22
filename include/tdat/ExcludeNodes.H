#ifndef EXCLUDENODES_H
#define EXCLUDENODES_H

#include <cctype>
#include <map>
#include <string>

// The compute nodes a machine's jobs must not run on (#1401): the CONFIG key
// excludeNodes, a comma-separated list in Slurm's host-list form
// ("b-cn[1706-1708],b-cn1801").  scripts/gensub has the same check
// (hostList) and writes the #SBATCH --exclude line; the two are compared by
// tests/queues/exclude_nodes_test.py.  Header-only so a test can use it
// without the libraries.
namespace ExcludeNodes
{
    inline const char* key() { return "excludeNodes"; }

    // Slurm is the only manager here with a request for this.
    inline bool supported(const std::string& qmgr)
    {
        std::string q = qmgr;
        for (size_t i = 0; i < q.size(); i++)
            q[i] = (char)std::tolower((unsigned char)q[i]);
        return q == "slurm";
    }

    inline bool digit(char c) { return c >= '0' && c <= '9'; }
    inline bool alnum(char c)
    {
        return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    // A number of 1 to 9 digits at p; moves p past it.
    inline bool number(const std::string& s, size_t& p, long& n)
    {
        size_t b = p;
        n = 0;
        while (p < s.size() && digit(s[p]) && p - b < 9)
            n = n * 10 + (s[p++] - '0');
        return p > b && (p == s.size() || !digit(s[p]));
    }

    // "[1-3,7]" at p; moves p past the bracket.
    inline bool ranges(const std::string& s, size_t& p)
    {
        do {
            p++;                                 // the '[' or a ','
            long lo, hi;
            if (!number(s, p, lo)) return false;
            if (p < s.size() && s[p] == '-')
                if (!number(s, ++p, hi) || hi < lo) return false;
        } while (p < s.size() && s[p] == ',');
        return p < s.size() && s[p++] == ']';
    }

    // The list without blanks around its commas in `out`; false when it is
    // not a host list.  What passes holds only letters, digits and . _ - [ ]
    // and commas, so it cannot add anything else to a job script.
    inline bool parse(const std::string& text, std::string& out)
    {
        out = "";
        size_t p = 0;
        for (;;)
        {
            while (p < text.size() && (text[p] == ' ' || text[p] == '\t')) p++;
            size_t b = p;
            if (p == text.size() || !alnum(text[p])) return false;
            while (p < text.size())
            {
                char c = text[p];
                if (c == '[') { if (!ranges(text, p)) return false; }
                else if (alnum(c) || c == '.' || c == '_' || c == '-') p++;
                else break;
            }
            out += text.substr(b, p - b);
            while (p < text.size() && (text[p] == ' ' || text[p] == '\t')) p++;
            if (p == text.size()) return true;
            if (text[p++] != ',') return false;
            out += ",";
        }
    }

    inline std::string error()
    {
        return "Excluded nodes must be node names separated by commas; a "
               "range is written cn[101-104] or cn[101,107].";
    }

    // What the settings ask for, for display: the list on Slurm, else "".
    // bad is set when there is a list that cannot be used.
    inline std::string list(const std::map<std::string, std::string>& cfg,
                            const std::string& qmgr, bool& bad)
    {
        bad = false;
        std::map<std::string, std::string>::const_iterator it =
            cfg.find("excludenodes");
        std::string out;
        if (!supported(qmgr) || it == cfg.end() || it->second.empty())
            return "";
        bad = !parse(it->second, out);
        return bad ? "" : out;
    }

    // Slurm refuses the whole job when one listed node is not in its cluster
    // and names neither the node nor the list.  What to add to its answer to a
    // submit; "" when that is not what it says or there is no list.
    inline std::string refusal(const std::map<std::string, std::string>& cfg,
                               const std::string& qmgr,
                               const std::string& answer)
    {
        bool bad;
        const std::string nodes = list(cfg, qmgr, bad);
        if (nodes.empty() || answer.find("Invalid node name") == std::string::npos)
            return "";
        return "The excluded nodes of this machine are " + nodes + ". One of "
               "them may no longer be in the cluster: take it off the list in "
               "Register Machines, Job script tab.";
    }

    // For the launch, which warns and goes on; "" when all is well.
    inline std::string warning(const std::map<std::string, std::string>& cfg,
                               const std::string& qmgr)
    {
        bool bad;
        list(cfg, qmgr, bad);
        return bad ? "This machine's list of excluded nodes is not a node "
                     "list, so the job is submitted without it and can run "
                     "on any node. " + error() + " It is in Register "
                     "Machines, Job script tab." : "";
    }
}

#endif
