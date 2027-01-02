#ifndef PREFLABELS_HH
#define PREFLABELS_HH

///////////////////////////////////////////////////////////////////////////////
// Global Preferences
///////////////////////////////////////////////////////////////////////////////
class PrefLabels {
  public:
static const char *GLOBALPREFFILE;

static const char *COLORPREFFILE;

static const char *GATEWAYPREFFILE;

// RunState keys - these are booleans
static const char *stateCreated     ;
static const char *stateReady       ;
static const char *stateSubmitted   ;
static const char *stateRunning     ;
static const char *stateWaiting     ;
static const char *stateCompleted   ;
static const char *stateKilled      ;
static const char *stateUnsuccessful;
static const char *stateFailed      ;
static const char *stateLoaded      ;
static const char *stateSystem      ;

static const char *FONTSIZE         ;
static const char *USESYSTEMFONT    ;
static const char *COLORTHEME       ;
static const char *DATEFORMAT       ;
static const char *TIMEFORMAT       ;

// %g doesn't work that well - the precision is the total number of digits
// printed.  The width is only used for padding.  For most numbers,
// doubleFormat works fine.  However for some output values we users want
// lots of precision, use the preciseDoubleFormat.  According to Robert
// H., everything after 10 decimals is junk.
static const char *DOUBLEFORMAT       ;
static const char *PRECISEDOUBLEFORMAT ;

static const char *ERRORBEEP        ;
static const char *WARNINGBEEP      ;
static const char *CONFIRMEXIT      ;
static const char *FOCUSFOLLOWMOUSE ;
static const char *LEFTCLICKNEWAPP  ;
static const char *CLOSESHELLS      ;
static const char *SAVEPASSWORDS    ;
static const char *SHOWBUSY         ;
static const char *UNITFAMILY       ;
static const char *ALWAYSONTOP      ;
static const char *ORIENTATION      ;

// External programs (strings). Empty or absent means the built-in default.
static const char *EDITOR           ;
static const char *TERMINAL         ;
static const char *BROWSER          ;
static const char *POVRAY           ;
static const char *QUICKTRANSPARENCY;   // Boolean: stippled lobes, not accurate blending (Coin viewer)
static const char *LOCALDATA        ;   // Boolean: local data folder, not a server
static const char *LOCALDATAFOLDER  ;   // String: that folder; empty is ~/.ECCE-local
static const char *LOCALDATAMOVETO  ;   // String: move it here at the next start
static const char *BUILTINSSH       ;   // Boolean: unused; old preference files still carry it
static const char *DISCARDBINARIES  ;   // Boolean: drop a code's binary files once results.h5 passed its checks (G16 .chk)
static const char *ECCEQMMODIAGRAM  ;   // Boolean: offer the MO diagram for ECCE-QM calculations
static const char *UPDATECHECK      ;   // Boolean: look for newer releases (#273)
static const char *UPDATEPREVIEWS   ;   // Boolean: previews too, for a stable install
static const char *UPDATELAST       ;   // String: seconds since the epoch of the last look
static const char *UPDATEFOUND      ;   // String: newer version found, "" for none
static const char *UPDATEFOUNDURL   ;   // String: its release page
static const char *UPDATEDISMISSED  ;   // String: version the user asked not to hear about
static const char *ELEMENTCOLOURS   ;   // String: "jmol" (default) or "ecce", the element colour scheme
static const char *STATEICONSTYLE ;   // String: "shaded" (default) or "flat", the run-state icon style
static const char *TAILINTERMINAL   ;   // Boolean: Tail in the Terminal, not ECCE's own window


/*
static const char *energyUnit       ;
static const char *distanceUnit     ;
static const char *frequencyUnit    ;
*/

static const char *bstTemplateDir   ;

///////////////////////////////////////////////////////////////////////////////
// Periodic Table Element Colors
///////////////////////////////////////////////////////////////////////////////
static const char *atomPrefFile  ;


static const char *fontLabel;
static const char *fontLabelNonbold;
static const char *fontLabelSmall;
static const char *fontLabelBig;
static const char *fontBanner;
static const char *fontTextTypein;
static const char *fontFixedWidth;
static const char *fontFixedNonbold;
static const char *fontUnimplemented;

};

#endif /* PREFLABELS_HH */
