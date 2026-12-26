/**
 * @file
 *
 *
 */
#ifndef WXCALCIMPORT_H_
#define WXCALCIMPORT_H_

#include "comm/JobParser.H"
#include "wxgui/ewxFileDialog.H"

class WxCalcImportClient;


/**
 * This class provides an interface for the user to import a 
 * calculation.  The user picks a calculation output file and the
 * code is determined automatially.
 */
class WxCalcImport : public ewxFileDialog
{

   public:
      WxCalcImport(wxWindow* parent);

      virtual ~WxCalcImport();

      void registerListener(WxCalcImportClient *l);
      void importCalc();
      void importFile(const string& fileSpec);
      // Asks for the output file; "" if none was chosen.
      string chooseFile();
      // Needs no dialog. read: see JobParser::ReadFn.
      static void importFile(const string& fileSpec, WxCalcImportClient *listener,
                             const JobParser::ReadFn& read = nullptr);

   protected:

      /** The client that is interested in import operations */
      WxCalcImportClient *p_listener;

};

#endif
