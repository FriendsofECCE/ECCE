// The wx view of a details::Model: builds the widgets, forwards user edits
// to the model and mirrors the model's state back.  Also the UDP transport
// to the Calculation Editor.
#ifndef ECCE_DETAILS_PANEL_H
#define ECCE_DETAILS_PANEL_H

#include "DetailsModel.h"

#include <wx/wx.h>
#include <functional>

class wxDatagramSocket;
class wxIPV4address;

namespace details {

// A unit as the user reads it ("eV/A" as eV/Å); the stored unit stays.
wxString shownUnit(const std::string& unit);

// UDP datagrams to 127.0.0.1:port, as the Python dialogs send them.
class UdpTransport : public Transport {
public:
  explicit UdpTransport(long port);
  ~UdpTransport();
  void send(const std::string& datagram) override;
private:
  wxDatagramSocket *sock_;
  wxIPV4address *peer_;
};

class DetailsPanel : public wxPanel, public View {
public:
  // host: the dialog's frame (newFrame()), or a panel the dialog is embedded
  // in (the Calculation Editor's Set-up tab); onClose then replaces destroying
  // it, and onLayout tells the host that the content may have a new size.
  DetailsPanel(wxWindow *host, Model& model,
               std::function<void()> onClose = std::function<void()>(),
               std::function<void()> onLayout = std::function<void()>());
  static wxFrame *newFrame();
  // Size the frame to the content, at most to the screen; the rest scrolls.
  void fitFrame();
  void itemUpdated(int index) override;
  void status(const std::string& text, Severity s) override;
  void resetEnabled(bool on) override;
  void layoutChanged() override;
  void closeRequested() override;

private:
  struct W {
    wxWindow *w = 0, *w2 = 0;
    wxStaticText *lab = 0, *unitLab = 0;
    wxString note;                 // a note's text before it is wrapped
  };
  int noteWidth_ = 0;              // notes wrap here; 0 = not yet known
  void setNote(W& w, const wxString& text);
  void wrapNotes();
  Model& model_;
  wxWindow *frame_;
  std::function<void()> onClose_, onLayout_;
  wxScrolledWindow *scroll_ = 0;   // only in a frame; a host scrolls itself
  wxSize natural_;                 // the content's size at the last fit
  std::vector<W> w_;
  wxPanel *footer_ = 0;
  wxTextCtrl *msg_ = 0;
  wxButton *resetBtn_ = 0;
  wxTimer *colorTimer_ = 0, *messageTimer_ = 0;
  wxTimer sideTimer_;
  std::string helpURL_;

  void build();
  void buildFooter();
  void edited(int index);
  void onReset();
  wxSize wantedClientSize();
  void growFrame();
};

wxFont themeFont();

}  // namespace details
#endif
