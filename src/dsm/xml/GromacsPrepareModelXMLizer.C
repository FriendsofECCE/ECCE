#include <sstream>
#include <stdlib.h>

#include <xercesc/dom/DOMDocument.hpp>
#include <xercesc/dom/DOMElement.hpp>

#include "util/EcceMap.H"
#include "dsm/BasicDOMParser.H"
#include "dsm/GromacsPrepareModel.H"
#include "dsm/GromacsPrepareModelXMLizer.H"

using std::string;

const string GromacsPrepareModelXMLizer::ROOTELEMENT = "GromacsPrepareModel";

// Text from a pack's dialog and builder: it may hold any character.
static string escaped(const string& text)
{
   string out;
   for (size_t i = 0; i < text.size(); i++) {
      if (text[i] == '&') out += "&amp;";
      else if (text[i] == '<') out += "&lt;";
      else if (text[i] == '>') out += "&gt;";
      else out += text[i];
   }
   return out;
}

GromacsPrepareModelXMLizer::GromacsPrepareModelXMLizer() : XMLSerializer()
{
}

GromacsPrepareModelXMLizer::~GromacsPrepareModelXMLizer()
{
}

string GromacsPrepareModelXMLizer::mimetype() const
{
   return "text/xml/ecce-gromacspreparemodel";
}

void GromacsPrepareModelXMLizer::deserialize(const string& data,
                       Serializable& object, EcceMap& properties)
{
   GromacsPrepareModel *m = dynamic_cast<GromacsPrepareModel*>(&object);
   if (m == 0) return;

   BasicDOMParser parser;
   std::istringstream is(data);
   DOMDocument *doc = parser.parse(is);
   DOMElement *root = doc->getDocumentElement();

   string v;
   if (!(v = getTagValue(root, "Source")).empty()) m->source(v);
   if (!(v = getTagValue(root, "ForceField")).empty()) m->forceField(v);
   if (!(v = getTagValue(root, "WaterModel")).empty()) m->waterModel(v);
   if (!(v = getTagValue(root, "Histidine")).empty()) m->histidine(v);
   if (!(v = getTagValue(root, "IgnoreHydrogens")).empty())
      m->ignoreHydrogens(atoi(v.c_str()) != 0);
   if (!(v = getTagValue(root, "MergeChains")).empty())
      m->mergeChains(atoi(v.c_str()) != 0);
   // a task stored before the option existed neutralises, as it always did
   if (!(v = getTagValue(root, "Neutralise")).empty())
      m->neutralise(atoi(v.c_str()) != 0);
   if (!(v = getTagValue(root, "BoxType")).empty()) m->boxType(v);
   if (!(v = getTagValue(root, "BoxDistance")).empty())
      m->boxDistance(atof(v.c_str()));
   m->boxCenter(getTagValue(root, "BoxCenter"));
   m->boxSize(getTagValue(root, "BoxSize"));
   if (!(v = getTagValue(root, "IonConcentration")).empty())
      m->ionConcentration(atof(v.c_str()));
   if (!(v = getTagValue(root, "IonMinDistance")).empty())
      m->ionMinDistance(atof(v.c_str()));
   if (!(v = getTagValue(root, "PositiveIon")).empty()) m->positiveIon(v);
   if (!(v = getTagValue(root, "NegativeIon")).empty()) m->negativeIon(v);
   if (!(v = getTagValue(root, "MinffVariant")).empty()) m->minffVariant(v);
   m->minffMineral(getTagValue(root, "MinffMineral"));
   if (!(v = getTagValue(root, "MinffAngleK")).empty())
      m->minffAngleK(atoi(v.c_str()));
   if (!(v = getTagValue(root, "MinffReplicate")).empty()) m->minffReplicate(v);
   m->minffSubstitutions(getTagValue(root, "MinffSubstitutions"));
   m->minffSeed(getTagValue(root, "MinffSeed"));
   m->minffCell(getTagValue(root, "MinffCell"));
   if (!(v = getTagValue(root, "MinffStructure")).empty()) m->minffStructure(v);
   m->minffSummary(getTagValue(root, "MinffSummary"));
   static const char *BOX[] = { "KIND1", "KIND2", "AMOUNT", "N1", "N2", "X2", "SIZEBY",
                                "RHO", "EDGE", "CELLS", "GAP", "VACUUM", "ATOM1", "ATOM2", "MOL1", "MOL2" };
   for (size_t i = 0; i < sizeof(BOX) / sizeof(BOX[0]); i++)
      if (!(v = getTagValue(root, (string("Box") + BOX[i]).c_str())).empty())
         m->boxKey(BOX[i], v);
   m->builtName(getTagValue(root, "BuiltName"));
   m->builtValues(getTagValue(root, "BuiltValues"));
   m->builtWith(getTagValue(root, "BuiltWith"));
   m->builtText(getTagValue(root, "BuiltText"));
   if (!(v = getTagValue(root, "MinffIonSet")).empty()) m->minffIonSet(v);
   // a task stored before ClayFF was offered is MINFF
   if (!(v = getTagValue(root, "MineralForceField")).empty()) m->mineralForceField(v);
   if (!(v = getTagValue(root, "ClayffBend")).empty()) m->clayffBend(v);
   if (!(v = getTagValue(root, "ClayffRigidWater")).empty())
      m->clayffRigidWater(atoi(v.c_str()) != 0);
}

void GromacsPrepareModelXMLizer::serialize(const Serializable& object,
                        string& data, EcceMap& properties)
{
   data = "";
   const GromacsPrepareModel *m =
      dynamic_cast<const GromacsPrepareModel*>(&object);
   if (m == 0) return;

   std::ostringstream os;
   os << xmlHeader() << "\n<" << ROOTELEMENT << ">\n"
      << "<Source>" << m->source() << "</Source>\n"
      << "<ForceField>" << m->forceField() << "</ForceField>\n"
      << "<WaterModel>" << m->waterModel() << "</WaterModel>\n"
      << "<Histidine>" << m->histidine() << "</Histidine>\n"
      << "<IgnoreHydrogens>" << (m->ignoreHydrogens() ? 1 : 0)
      << "</IgnoreHydrogens>\n"
      << "<MergeChains>" << (m->mergeChains() ? 1 : 0) << "</MergeChains>\n"
      << "<Neutralise>" << (m->neutralise() ? 1 : 0) << "</Neutralise>\n"
      << "<BoxType>" << m->boxType() << "</BoxType>\n"
      << "<BoxDistance>" << m->boxDistance() << "</BoxDistance>\n"
      << "<BoxCenter>" << m->boxCenter() << "</BoxCenter>\n"
      << "<BoxSize>" << m->boxSize() << "</BoxSize>\n"
      << "<IonConcentration>" << m->ionConcentration()
      << "</IonConcentration>\n"
      << "<IonMinDistance>" << m->ionMinDistance() << "</IonMinDistance>\n"
      << "<PositiveIon>" << m->positiveIon() << "</PositiveIon>\n"
      << "<NegativeIon>" << m->negativeIon() << "</NegativeIon>\n"
      << "<MinffVariant>" << m->minffVariant() << "</MinffVariant>\n"
      << "<MinffMineral>" << m->minffMineral() << "</MinffMineral>\n"
      << "<MinffAngleK>" << m->minffAngleK() << "</MinffAngleK>\n"
      << "<MinffReplicate>" << m->minffReplicate() << "</MinffReplicate>\n"
      << "<MinffSubstitutions>" << m->minffSubstitutions()
      << "</MinffSubstitutions>\n"
      << "<MinffSeed>" << m->minffSeed() << "</MinffSeed>\n"
      << "<MinffStructure>" << m->minffStructure() << "</MinffStructure>\n"
      << "<MinffCell>" << m->minffCell() << "</MinffCell>\n"
      << "<MinffSummary>" << m->minffSummary() << "</MinffSummary>\n"
      << "<MinffIonSet>" << m->minffIonSet() << "</MinffIonSet>\n"
      << "<MineralForceField>" << m->mineralForceField() << "</MineralForceField>\n"
      << "<ClayffBend>" << m->clayffBend() << "</ClayffBend>\n"
      << "<ClayffRigidWater>" << (m->clayffRigidWater() ? 1 : 0)
      << "</ClayffRigidWater>\n";
   for (std::map<string, string>::const_iterator it = m->boxKeys().begin();
        it != m->boxKeys().end(); ++it)
      os << "<Box" << it->first << ">" << it->second << "</Box" << it->first << ">\n";
   if (m->source() == "built")
      os << "<BuiltName>" << escaped(m->builtName()) << "</BuiltName>\n"
         << "<BuiltValues>" << escaped(m->builtValues()) << "</BuiltValues>\n"
         << "<BuiltWith>" << escaped(m->builtWith()) << "</BuiltWith>\n"
         << "<BuiltText>" << escaped(m->builtText()) << "</BuiltText>\n";
   os << "</" << ROOTELEMENT << ">\n";
   data = os.str();
}
