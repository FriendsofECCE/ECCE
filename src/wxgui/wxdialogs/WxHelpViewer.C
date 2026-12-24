#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "wx/dcclient.h"
#include "wx/dcmemory.h"
#include "wx/dir.h"
#include "wx/ffile.h"
#include "wx/filename.h"
#include "wx/sizer.h"
#include "wx/splitter.h"
#include "wx/textfile.h"

#include <regex>
#include <stdlib.h>
#include <unistd.h>

#include "util/BrowserHelp.H"
#include "util/Ecce.H"
#include "wxgui/WxHelpViewer.H"

enum { ID_BACK = wxID_HIGHEST + 700, ID_FORWARD, ID_BROWSER, ID_TOC };

wxWeakRef<WxHelpViewer> WxHelpViewer::p_instance;

wxBEGIN_EVENT_TABLE(WxHelpViewer, wxFrame)
    EVT_BUTTON(ID_BACK, WxHelpViewer::onBack)
    EVT_BUTTON(ID_FORWARD, WxHelpViewer::onForward)
    EVT_BUTTON(ID_BROWSER, WxHelpViewer::onBrowser)
    EVT_LISTBOX(ID_TOC, WxHelpViewer::onContents)
    EVT_HTML_LINK_CLICKED(wxID_ANY, WxHelpViewer::onLink)
    EVT_UPDATE_UI(ID_BACK, WxHelpViewer::onUpdateBack)
    EVT_UPDATE_UI(ID_FORWARD, WxHelpViewer::onUpdateForward)
wxEND_EVENT_TABLE()


std::string WxHelpViewer::helpDir()
{
    const char* d = getenv("ECCE_HELP_DIR");
    if (d != NULL && *d != '\0')
        return d;
    return std::string(Ecce::ecceHome()) + "/doc/help";
}


std::string WxHelpViewer::helpRef(const std::string& version)
{
    static const std::regex tagged(
        "[0-9]+\\.[0-9]+\\.[0-9]+(-(alpha|beta)\\.[0-9]+)?");
    return std::regex_match(version, tagged) ? "v" + version : "main";
}


std::string WxHelpViewer::pageForKey(const std::string& key)
{
    static const struct { const char* key; const char* page; } chapters[] = {
        {"Organizer", "calculation-steps.html#1-create-a-project"},
        {"WxBuilder", "calculation-steps.html#3-build-the-molecule"},
        {"Builder", "calculation-steps.html#3-build-the-molecule"},
        {"CalculationEditor", "calculation-steps.html#4-set-up-the-calculation"},
        {"Launcher", "calculation-steps.html#5-launch"},
        {"MachineBrowser", "machines.html"},
        {"GROMACSMDPrepare", "gromacs-prepare.html"},
        {"BuilderRotamers", "importing-a-structure.html#find-the-lowest-rotamer"},
        {"BuilderWaterShell", "importing-a-structure.html#complete-the-shell-of-an-ion"},
        {"BuilderIonLigands", "importing-a-structure.html#put-ligands-round-an-ion"},
        {"BuilderIonSites", "importing-a-structure.html#find-the-sites-of-an-ion-on-a-cluster"},
        {"BuilderSolvate", "importing-a-structure.html#fill-a-box-with-solvent"},
        //  The page for setting up codes on the platform ECCE runs on.
#if defined(__APPLE__)
        {"RunningCodes", "running-codes-on-macos.html"},
#elif defined(_WIN32)
        {"RunningCodes", "running-codes-on-windows.html"},
#else
        {"RunningCodes", "running-codes-on-linux.html"},
#endif
    };
    std::string k = key.substr(0, key.find('.'));
    for (const auto& c : chapters)
        if (k == c.key)
            return c.page;
    return "index.html";
}


WxHelpViewer* WxHelpViewer::showKey(const std::string& key)
{
    return show(pageForKey(key));
}


bool WxHelpViewer::snapshot(const std::string& png)
{
    for (int i = 0; i < 3; i++)
    {
        Update();
        wxTheApp->Yield(true);
        wxMilliSleep(50);
    }
    wxSize sz = GetClientSize();
    wxClientDC screen(this);
    wxBitmap bmp(sz.x, sz.y);
    wxMemoryDC mem(bmp);
    mem.Blit(0, 0, sz.x, sz.y, &screen, 0, 0);
    mem.SelectObject(wxNullBitmap);
    return bmp.ConvertToImage().SaveFile(wxString::FromUTF8(png.c_str()),
                                         wxBITMAP_TYPE_PNG);
}


void WxHelpViewer::testSnapshot(const std::string& app)
{
    const char* png = getenv("ECCE_TEST_HELP");
    if (png == NULL || *png == '\0')
        return;
    WxHelpViewer* v = instance();
    bool saved = v != NULL && v->snapshot(png);
    fprintf(stderr, "ECCE_TEST_HELP: %s: page %s, %s\n", app.c_str(),
            v != NULL ? v->currentPage().c_str() : "(not installed)",
            saved ? "saved" : "not saved");
    if (v != NULL)
        fprintf(stderr, "ECCE_TEST_HELP: %s: view %s\n", app.c_str(),
                v->viewState().c_str());
    //  ECCE_TEST_HELP_CONTENTS=<title>: choose that entry of the contents list,
    //  then follow the page's link to ECCE_TEST_HELP_LINK.
    const char* title = getenv("ECCE_TEST_HELP_CONTENTS");
    if (v != NULL && title != NULL)
    {
        int i = v->p_toc->FindString(wxString::FromUTF8(title), true);
        if (i != wxNOT_FOUND)
            v->load(std::string(v->p_tocFiles[i].utf8_str()));
        saved = v->snapshot(png);
        fprintf(stderr, "ECCE_TEST_HELP: %s: contents %d %s\n", app.c_str(), i,
                v->currentPage().c_str());
        const char* link = getenv("ECCE_TEST_HELP_LINK");
        if (link != NULL && v->ownPage(link))
            fprintf(stderr, "ECCE_TEST_HELP: %s: link %s\n", app.c_str(),
                    v->currentPage().c_str());
    }
    fflush(stderr);
    _exit(saved ? 0 : 1);
}


WxHelpViewer* WxHelpViewer::show(const std::string& page)
{
    std::string dir = helpDir();
    if (access((dir + "/index.html").c_str(), R_OK) != 0)
    {
        //  Not installed (a build without help): the source on GitHub.
        std::string f = page.substr(0, page.find('#'));
        if (f.size() > 5 && f.compare(f.size() - 5, 5, ".html") == 0)
            f = f.substr(0, f.size() - 5) + ".md";
        else
            f = "index.md";
        BrowserHelp().showPage(
            "https://github.com/FriendsofECCE/ECCE/blob/" +
            helpRef(Ecce::ecceVersion()) + "/help/src/" + f);
        return NULL;
    }
    if (p_instance == NULL)
        p_instance = new WxHelpViewer(dir);
    p_instance->load(page.empty() ? "index.html" : page);
    p_instance->Show();
    p_instance->Raise();
    return p_instance;
}


WxHelpViewer::WxHelpViewer(const std::string& dir)
    : StableFrame(NULL, wxID_ANY, "ECCE Help", wxDefaultPosition, wxSize(900, 700)),
      p_dir(dir)
{
    wxPanel* panel = new wxPanel(this);
    wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);

    wxBoxSizer* bar = new wxBoxSizer(wxHORIZONTAL);
    p_back = new wxButton(panel, ID_BACK, "Back");
    p_forward = new wxButton(panel, ID_FORWARD, "Forward");
    bar->Add(p_back, 0, wxALL, 4);
    bar->Add(p_forward, 0, wxTOP | wxBOTTOM | wxRIGHT, 4);
    bar->AddStretchSpacer(1);
    bar->Add(new wxButton(panel, ID_BROWSER, "Open in browser"), 0, wxALL, 4);
    top->Add(bar, 0, wxEXPAND);

    wxSplitterWindow* split = new wxSplitterWindow(panel, wxID_ANY);
    p_toc = new wxListBox(split, ID_TOC);
    p_html = new wxHtmlWindow(split, wxID_ANY, wxDefaultPosition,
                              wxDefaultSize, wxHW_SCROLLBAR_AUTO);
    split->SplitVertically(p_toc, p_html, 220);
    split->SetMinimumPaneSize(120);
    top->Add(split, 1, wxEXPAND);
    panel->SetSizer(top);

    wxTextFile toc(wxString::FromUTF8((dir + "/toc.txt").c_str()));
    if (toc.Open(wxConvUTF8))
        for (wxString l = toc.GetFirstLine(); !toc.Eof(); l = toc.GetNextLine())
        {
            int tab = l.Find('\t');
            if (tab == wxNOT_FOUND)
                continue;
            p_tocFiles.Add(l.Left(tab));
            p_toc->Append(l.Mid(tab + 1));
        }
    //  Then the pages of the installed code packs, by their full path.
    std::vector<std::string> folders = Ecce::codePartDirs(Ecce::CodeHelp);
    for (size_t i = 0; i + 1 < folders.size(); i++)
    {
        wxArrayString pages;
        wxDir::GetAllFiles(wxString::FromUTF8(folders[i].c_str()), &pages,
                           "*.html", wxDIR_FILES);
        pages.Sort();
        for (const wxString& page : pages)
        {
            wxString text;
            wxFFile file(page);
            if (!file.IsOpened() || !file.ReadAll(&text, wxConvUTF8))
                continue;
            const int from = text.Find("<title>"), to = text.Find("</title>");
            wxString title = from == wxNOT_FOUND || to < from
                ? wxString() : text.Mid(from + 7, to - from - 7);
            p_tocFiles.Add(page);
            p_toc->Append(title.empty() ? wxFileName(page).GetName() : title);
        }
    }
    CentreOnScreen();
    p_html->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
        e.Skip();
        CallAfter(&WxHelpViewer::scrollToAnchor);
    });
}


//  The anchor heading's y (document pixels), the scroll offset and the
//  visible height, in one line.
std::string WxHelpViewer::viewState() const
{
    wxString a = p_html->GetOpenedAnchor();
    int ppx = 0, ppy = 0, vx = 0, vy = 0, w = 0, h = 0, ay = -1;
    p_html->GetScrollPixelsPerUnit(&ppx, &ppy);
    p_html->GetViewStart(&vx, &vy);
    p_html->GetClientSize(&w, &h);
    wxHtmlCell* root = p_html->GetInternalRepresentation();
    if (root != NULL && !a.empty())
    {
        const wxHtmlCell* c = root->Find(wxHTML_COND_ISANCHOR, &a);
        if (c != NULL)
            ay = c->GetAbsPos().y;
    }
    return wxString::Format("anchor_y=%d scroll_y=%d view_h=%d view_w=%d",
                            ay, vy * ppy, h, w).ToStdString();
}


//  LoadPage() scrolls to the anchor in a layout made before the window has
//  its size (20 px high, 0 wide); the text then reflows and the offset points
//  elsewhere.  So scroll again once the window is on screen, and on each size
//  event until then.
void WxHelpViewer::scrollToAnchor()
{
    if (!p_scrollPending)
        return;
    wxString a = p_html->GetOpenedAnchor();
    wxHtmlCell* root = p_html->GetInternalRepresentation();
    if (!a.empty() && root != NULL)
    {
        const wxHtmlCell* c = root->Find(wxHTML_COND_ISANCHOR, &a);
        int ppy = 0;
        p_html->GetScrollPixelsPerUnit(NULL, &ppy);
        if (c != NULL && ppy > 0)
            p_html->Scroll(-1, c->GetAbsPos().y / ppy);
    }
    if (p_html->IsShownOnScreen() && p_html->GetClientSize().x > 100)
        p_scrollPending = false;
}


std::string WxHelpViewer::currentPage() const
{
    wxString f = wxFileName(p_html->GetOpenedPage()).GetFullName();
    wxString a = p_html->GetOpenedAnchor();
    // GetOpenedPage() may already carry the anchor.
    if (!a.empty() && f.Find('#') == wxNOT_FOUND)
        f += "#" + a;
    return std::string(f.utf8_str());
}


void WxHelpViewer::load(const std::string& page)
{
    const bool full = wxFileName(wxString::FromUTF8(page.c_str())).IsAbsolute();
    p_html->LoadPage(wxString::FromUTF8((full ? page : p_dir + "/" + page).c_str()));
    p_scrollPending = true;
    CallAfter(&WxHelpViewer::scrollToAnchor);
    wxString f = wxString::FromUTF8(page.substr(0, page.find('#')).c_str());
    int i = p_tocFiles.Index(f);
    if (i != wxNOT_FOUND)
        p_toc->SetSelection(i);
    else
        p_toc->SetSelection(wxNOT_FOUND);
}


//  A pack's page links to ECCE's own pages by name, as they do to each other,
//  but lies in another folder.  True when the link was one of those.
bool WxHelpViewer::ownPage(const std::string& href)
{
    const std::string file = href.substr(0, href.find('#'));
    wxFileName here(p_html->GetOpenedPage().BeforeFirst('#'));
    if (file.empty() || here.GetPath() == wxString::FromUTF8(p_dir.c_str()) ||
        wxFileExists(here.GetPathWithSep() + wxString::FromUTF8(file.c_str())) ||
        access((p_dir + "/" + file).c_str(), R_OK) != 0)
        return false;
    load(href);
    return true;
}


void WxHelpViewer::onBack(wxCommandEvent&)
{
    p_html->HistoryBack();
}


void WxHelpViewer::onForward(wxCommandEvent&)
{
    p_html->HistoryForward();
}


void WxHelpViewer::onBrowser(wxCommandEvent&)
{
    wxFileName here(p_html->GetOpenedPage().BeforeFirst('#'));
    std::string f = (here.IsAbsolute() ? std::string(here.GetPath().utf8_str())
                                       : p_dir) + "/" + currentPage();
    BrowserHelp().showPage("file://" + f);
}


void WxHelpViewer::onContents(wxCommandEvent& e)
{
    int i = e.GetSelection();
    if (i >= 0 && i < (int)p_tocFiles.size())
        load(std::string(p_tocFiles[i].utf8_str()));
}


void WxHelpViewer::onLink(wxHtmlLinkEvent& e)
{
    wxString href = e.GetLinkInfo().GetHref();
    if (href.StartsWith("http://") || href.StartsWith("https://"))
    {
        BrowserHelp().showPage(std::string(href.utf8_str()));
        return;
    }
    if (ownPage(std::string(href.utf8_str())))
        return;
    e.Skip();
}


void WxHelpViewer::onUpdateBack(wxUpdateUIEvent& e)
{
    e.Enable(p_html->HistoryCanBack());
}


void WxHelpViewer::onUpdateForward(wxUpdateUIEvent& e)
{
    e.Enable(p_html->HistoryCanForward());
}
