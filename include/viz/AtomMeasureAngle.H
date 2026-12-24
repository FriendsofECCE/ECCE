#ifndef  __ATOMMEASUREANGLE_HH
#define  __ATOMMEASUREANGLE_HH

#include <string>
using std::string;
  
#include "inv/SbLinear.H"
#include "inv/fields/SoSFBitMask.H"
#include "inv/fields/SoSFFloat.H"
#include "inv/nodes/SoShape.H"
#include "inv/fields/SoSFVec3f.H"
#include "inv/nodes/SoLineSet.H"

#include "inv/ChemKit/ChemData.H"

#include "viz/AtomLinks.H"

class SGFragment;
class TAtm;

class AtomMeasureAngle : public SoLineSet {

   SO_NODE_HEADER(AtomMeasureAngle);

public:

  // Initializes this class
  static void   initClass();

  AtomMeasureAngle();
  AtomMeasureAngle(SGFragment *,TAtm *,TAtm *, TAtm *,SoSeparator *);
  AtomMeasureAngle(int, int, int, ChemData* ) ;

  // Accessors
  SoSeparator *getParent();
  SGFragment  *getFragment();
  TAtm *atom1();
  TAtm *atom2();
  TAtm *atom3();
  float getAngle();

  /// Where the value text was last drawn (model space) and its length in
  /// characters, so a click on the number can be told from a miss.
  SbVec3f getLabelPosition() const { return p_labelPos; }
  int getLabelLength() const { return p_labelLen; }

  string getAngleName();

  void replaceSGFragment(SGFragment* frag) ;

  /// Finds the atoms again in frag; false if one of them is gone.
  bool relink(SGFragment *frag);
  
  void jump();

 protected:


  SoVertexProperty * p_line;

  int p_atFirst;     // First Point
  int p_atSecond;    // Second Point
  int p_atThird;     // Third Point
  string p_angleName;

  // For moving lines when atoms are deleted
  SGFragment *p_frag;
  SoSeparator *p_parent;

  // Current value
  SbVec3f p_labelPos;
  int p_labelLen = 0;
  AtomLinks p_links;
  void nameAtoms();   // the numbers in the label's name
  float p_value; 

   // This implements the GL rendering action. We will inherit
   // all other action behavior, including rayPick(), which is
   // defined by SoShape to pick against all of the triangles
   // created by generatePrimitives.
   virtual void  GLRender(SoGLRenderAction *action);


 private:

   // Destructor
   virtual ~AtomMeasureAngle();

 
};

#endif /* !__ATOMMEASUREANGLE_HH */
