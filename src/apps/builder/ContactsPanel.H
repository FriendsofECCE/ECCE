#ifndef CONTACTSPANEL__H
#define CONTACTSPANEL__H

#include <string>
#include <vector>

#include <wx/longlong.h>
#include <wx/timer.h>

#include "util/Contacts.H"
#include "VizPropertyPanel.H"

class SGFragment;
class SoGroup;
class SoSeparator;
class ContactsList;
class wxChoice;
class wxStaticText;

/**
 * First shells of metal ions and hydrogen bonds of the structure shown, or
 * the contacts of a selected atom, by the rules of ecce-contacts
 * (util/Contacts).  The table follows the frame shown; a selected row marks
 * its atoms and draws the distance.  Needs no calculation result.
 */
class ContactsPanel : public VizPropertyPanel
{
   DECLARE_DYNAMIC_CLASS(ContactsPanel)

   public:
      ContactsPanel();
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="Contacts");
      virtual ~ContactsPanel();

      //  The distance is a measure like any other; no overlay is taken over.
      virtual bool drawsInViewer() const { return false; }
      virtual bool Show(bool show=true);
      virtual void refresh();

      /** contacts all|metals|hbonds|atom N | row N | csv FILE | state */
      std::string scriptCommand(const std::vector<std::string>& w);

   private:
      enum What { ALL, METALS, HBONDS, ATOM };

      SGFragment *fragment() const;
      void onIdle();
      void compute();
      void fill();
      void mark(long row);
      void clearMeasure();
      void say(const wxString& text);
      bool writeCsv(const wxString& path);
      std::string tableText(char sep) const;

      wxChoice *p_what;
      ContactsList *p_list;
      wxStaticText *p_note;
      wxString p_noteText;
      wxTimer p_later;

      std::vector<Contacts::Atom> p_atoms;
      std::vector<Contacts::Row> p_rows;
      std::string p_pattern;
      bool p_cell;               // the structure has a lattice
      size_t p_signature;        // of the atoms the table was made from
      int p_centre;              // the atom of "Selected atom", -1 none
      wxLongLong p_computedAt;   // ms
      long p_cost;               // ms the last table took

      //  The measure of the selected row, held with the group it is in: the
      //  user may clear the measures, and the scene may go first.
      SoGroup *p_labels;
      SoSeparator *p_measure;
      Contacts::Row p_marked;    // the pair it joins
      bool p_filling;            // a row is selected by the program
      int p_noteWidth;
};

#endif
