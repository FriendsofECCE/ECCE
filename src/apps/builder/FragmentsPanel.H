#ifndef FRAGMENTSPANEL_H
#define FRAGMENTSPANEL_H

#include <functional>
#include <string>
#include <vector>

#include <wx/panel.h>

class wxButton;
class wxFlexGridSizer;
class wxStaticText;

class Builder;
class Fragment;

/**
 * Tools > Fragments: the fragments of the structure in the Builder
 * (tdat/Counterpoise.H).  A button that makes one of the selected atoms, a
 * row for each with its charge and spin, and one line saying what does not
 * add up.  Every edit goes through Builder::editFragments(), as the script
 * command does.
 */
class FragmentsPanel : public wxPanel
{
   public:
      explicit FragmentsPanel(Builder *builder);

      /** Follows the structure and the selection; the rows are built again
          only when they differ. */
      void refresh();

      /** For scripts and tests: works the control as a click does. False when
          it is missing or greyed. */
      bool press(const std::string& control, int value);
      /** What a user sees, on one line. */
      std::string state() const;

      /** Called when the rows need another width. */
      void onResize(const std::function<void()>& fn) { p_onResize = fn; }

   private:
      struct Row {
        int id = 0;
        std::vector<int> atoms;            // 0-based
        int charge = 0;
        int multiplicity = 1;              // negative: spin down
        std::vector<int> charges, allowed; // the choices offered
      };

      std::vector<Row> readRows();
      const Row *row(int id) const;
      void build();
      void fit();
      void edit(const wxString& name,
                const std::function<bool(Fragment&, std::string&)>& change);
      void setState(int id, int charge, int multiplicity);
      wxWindow *control(const std::string& name) const;

      Builder *p_builder;
      wxButton *p_new;
      wxPanel *p_table;
      wxStaticText *p_text;
      std::vector<Row> p_rows;
      std::string p_signature;
      std::string p_remark;
      std::string p_error;       // of the last edit, until the next change
      std::string p_shown;       // the text on the panel
      std::function<void()> p_onResize;
      int p_width = 0;
      size_t p_hidden = 0;       // fragments beyond the rows shown
      bool p_editable = false;
};

#endif
