/**
 * @file
 *
 * The detail area of the combined Set-up tab (#983, Normal layout): right
 * of the Calculation Editor, it shows one thing at a time: the Theory or
 * Runtype Details (the native .dlg dialog, embedded) or, with no detail
 * chosen, the input file as Save writes it.
 */
#ifndef SETUPAREA_HH
#define SETUPAREA_HH

#include <memory>
#include <string>
#include <vector>

#include "wx/panel.h"

class BasisPanel;
class LaunchEmbed;
class CalcEd;
class wxButton;
class wxStaticText;
class wxTextCtrl;
class wxTimer;
class wxToggleButton;
class wxSizerItem;

class SetupArea : public wxPanel
{
public:
  enum Kind { INPUT, THEORY, RUNTYPE, BASIS, LAUNCH, OUTPUT };

  SetupArea(wxWindow *parent, CalcEd *editor);
  ~SetupArea();

  // Embeds the details dialog that words (the program and arguments the editor
  // would run) names; false when it has no .dlg (the Python dialog runs).
  bool showDetails(Kind kind, const std::vector<std::string>& words);
  void showInput();
  // Output once the job is submitted, else the input.
  void showDefault();
  // The editor saw the calculation become submitted (or reset).
  void submittedChanged(bool on);
  // The file shown, in the external text editor.
  void openInEditor();
  // The job's primary output, read-only; it follows a running job.
  void showOutput();
  // The calculation's state changed: the output view reloads.
  void outputStateChanged();
  // The basis panel (BasisPanel) in place of the details.
  void showBasis();
  // The Launcher's panel (LaunchEmbed.H); false when the Launcher is not
  // linked in, and Launch... opens the tool as before.
  bool showLaunch();
  std::string launchGet(const std::string& what);
  bool launchGo();
  // The Launch panel is the one showing now.
  bool launchShown() const { return p_kind == LAUNCH && p_launch; }
  bool launchBusy() const;  // a launch is running its steps
  // Null unless showBasis() made it and it is still there.
  BasisPanel *basisPanel() const { return p_basisPanel; }
  void basisChanged();
  // A user edit of an embedded dialog's field (test hook "setup set").
  bool setValue(const std::string& name, const std::string& value);
  // Test hook "setup fits": the embedded controls cut off at the right edge.
  std::string clippedControls() const;
  // The details have no .dlg and opened as the Python dialog's window.
  void external(Kind kind);
  // Those details' window closed: the note no longer says it is open.
  void externalClosed(Kind kind);
  // The note above the preview, as shown ("" when hidden; test hook).
  wxString note() const;
  std::string previewShown() const;
  // The editor dropped or restarted these details (code or theory change).
  void closeDetails(Kind kind);
  // Save state changed: the preview reloads the deck.
  void statusChanged();
  Kind current() const { return p_kind; }
  // Folds this area's content away to its header button (the editor column
  // keeps its width); opening any view unfolds it.
  void fold(bool on);
  bool folded() const { return !p_foldHidden.empty(); }
  wxString describe() const;
  std::string previewText() const;
  static const char *kindName(Kind k);

private:
  struct Embedded;
  CalcEd *p_ed;
  wxStaticText *p_title;
  wxStaticText *p_note;
  // Details open in their own window (INPUT when none).
  Kind p_external = INPUT;
  wxButton *p_fold;
  std::vector<wxWindow*> p_foldHidden;   // what fold() hid, to show again
  wxTextCtrl *p_input;
  wxWindow *p_body;
  wxTimer *p_timer;
  wxTimer *p_outTimer;       // reloads the output of a running job
  wxButton *p_openEditor;    // the output in the external editor
  bool loadOutput(bool first);
  bool submitted() const;
  wxToggleButton *p_inBtn;
  wxToggleButton *p_outBtn;
  bool p_autoOutput = false;
  std::string p_lastGreyed;
  wxTimer *p_switchTimer = nullptr;   // leaves the Launch panel after a launch
  wxSizerItem *p_headSpacer = nullptr;
  bool p_dry = false;   // the preview shows unsaved settings
  void dryRun();
  std::unique_ptr<Embedded> p_emb;
  BasisPanel *p_basisPanel = 0;
  std::unique_ptr<LaunchEmbed> p_launch;
  Kind p_kind = INPUT;

  void drop();
  void fitBody();
  void mark();
};

#endif
