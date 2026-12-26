// Merges pack fragments into a resource descriptor twice, with
// ResourceDescriptor::mergeCodeFragments and with the plain version below that
// searches the document anew each time, and compares the serialised documents.
//   packMergeTest DESCRIPTOR [FRAGMENT...]
//   packMergeTest --installed          the descriptor and packs of ECCE_HOME
// Prints "same|different TYPES BYTES WALKS PLAINWALKS"; the walks through the
// whole document are counted on Linux only (-1 elsewhere).
#include <iostream>
#include <string>
#include <vector>

#include <xercesc/dom/DOM.hpp>
#include <xercesc/framework/MemBufFormatTarget.hpp>
#include <xercesc/util/PlatformUtils.hpp>

#include "dsm/ResourceDescriptor.H"
#include "dsm/BasicDOMParser.H"
#include "util/Ecce.H"
#include "util/SFile.H"

using std::cerr;
using std::vector;

static const DOMNode* watched = 0;
static long walks = 0;

#ifdef __linux__
#include <dlfcn.h>
// Every step of a live node list goes through this function of Xerces; a step
// from the document itself starts a walk. This program's copy is found first.
#define STEP_SYMBOL(ns) "_ZN11" ns "19DOMDeepNodeListImpl24nextMatchingElementAfterEPNS_7DOMNodeE"
#define TEXT_(x) #x
#define TEXT(x) TEXT_(x)
static const char* stepSymbol = STEP_SYMBOL(TEXT(XERCES_CPP_NAMESPACE));
extern "C" DOMNode* countedStep(void* list, DOMNode* from)
  __asm__(STEP_SYMBOL(TEXT(XERCES_CPP_NAMESPACE)));
extern "C" __attribute__((visibility("default"))) DOMNode* countedStep(void* list, DOMNode* from)
{
  static auto real = (DOMNode* (*)(void*, DOMNode*)) dlsym(RTLD_NEXT, stepSymbol);
  if (from == watched) walks++;
  return real(list, from);
}
#endif

static string attributeOf(DOMElement* element, const char* name)
{
  XMLCh* key = XMLString::transcode(name);
  char* value = XMLString::transcode(element->getAttribute(key));
  string ret(value);
  delete [] key;
  XMLString::release(&value);
  return ret;
}

// The reference: slow, and each lookup asks the document as it is now.
static void plainMerge(DOMDocument* doc, const vector<string>& files)
{
  DOMElement* root = doc->getDocumentElement();
  for (const string& file : files) {
    DOMDocument* fragment = 0;
    try {
      BasicDOMParser parser;
      fragment = parser.parse(SFile(file));
    } catch (...) {
      continue;
    }
    if (fragment == 0) continue;
    XMLCh* typeTag = XMLString::transcode("ResourceType");
    DOMNodeList* blocks = fragment->getElementsByTagName(typeTag);
    for (XMLSize_t i = 0; i < blocks->getLength(); i++) {
      DOMElement* block = (DOMElement*) blocks->item(i);
      string name = attributeOf(block, "name");
      DOMNodeList* have = doc->getElementsByTagName(typeTag);
      bool known = false;
      for (XMLSize_t k = 0; k < have->getLength() && !known; k++)
        known = attributeOf((DOMElement*) have->item(k), "name") == name;
      if (known) continue;
      root->appendChild(doc->importNode(block, true));

      XMLCh* byTag = XMLString::transcode("ContainedByResource");
      DOMNodeList* parents = block->getElementsByTagName(byTag);
      delete [] byTag;
      for (XMLSize_t k = 0; k < parents->getLength(); k++) {
        string parent = attributeOf((DOMElement*) parents->item(k), "name");
        DOMNodeList* all = doc->getElementsByTagName(typeTag);
        for (XMLSize_t m = 0; m < all->getLength(); m++) {
          DOMElement* holder = (DOMElement*) all->item(m);
          if (attributeOf(holder, "name") != parent) continue;
          XMLCh* containsTag = XMLString::transcode("Contains");
          DOMNodeList* lists = holder->getElementsByTagName(containsTag);
          delete [] containsTag;
          if (lists->getLength() == 0) break;
          XMLCh* entryTag = XMLString::transcode("ContainsResource");
          // A holder from the same fragment (GROMACS's study) lists it itself.
          DOMNodeList* entries = ((DOMElement*) lists->item(0))->getElementsByTagName(entryTag);
          bool listed = false;
          for (XMLSize_t n = 0; n < entries->getLength() && !listed; n++)
            listed = attributeOf((DOMElement*) entries->item(n), "name") == name;
          if (listed) {
            delete [] entryTag;
            break;
          }
          XMLCh* nameKey = XMLString::transcode("name");
          XMLCh* nameValue = XMLString::transcode(name.c_str());
          DOMElement* entry = doc->createElement(entryTag);
          entry->setAttribute(nameKey, nameValue);
          lists->item(0)->appendChild(entry);
          delete [] entryTag;
          delete [] nameKey;
          delete [] nameValue;
          break;
        }
      }
    }
    delete [] typeTag;
  }
}

static string serialised(DOMDocument* doc)
{
  XMLCh* core = XMLString::transcode("LS");
  DOMImplementation* implementation = DOMImplementationRegistry::getDOMImplementation(core);
  XMLString::release(&core);
  DOMLSSerializer* writer = ((DOMImplementationLS*) implementation)->createLSSerializer();
  DOMLSOutput* output = ((DOMImplementationLS*) implementation)->createLSOutput();
  MemBufFormatTarget target;
  output->setByteStream(&target);
  writer->write(doc, output);
  string ret((const char*) target.getRawBuffer(), target.getLen());
  output->release();
  writer->release();
  return ret;
}

int main(int argc, char** argv)
{
  if (argc < 2) return 2;
  string descriptor = argv[1];
  vector<string> files(argv + 2, argv + argc);
  if (descriptor == "--installed") {
    descriptor = string(Ecce::ecceDataPath()) + "/client/config/ResourceDescriptorRxn.xml";
    files = Ecce::codeFragments();
  }
  BasicDOMParser first, second;
  DOMDocument* merged = first.parse(SFile(descriptor));
  DOMDocument* plain = second.parse(SFile(descriptor));

  watched = merged;
  ResourceDescriptor::mergeCodeFragments(merged, files);
  const long mergedWalks = walks;
  walks = 0;
  watched = plain;
  plainMerge(plain, files);
  const long plainWalks = walks;
  watched = 0;

  const string a = serialised(merged), b = serialised(plain);
  XMLCh* tag = XMLString::transcode("ResourceType");
  const XMLSize_t types = merged->getElementsByTagName(tag)->getLength();
  XMLString::release(&tag);
#ifdef __linux__
  const bool counted = true;
#else
  const bool counted = false;
#endif
  std::cout << (a == b ? "same" : "different") << ' ' << types << ' ' << a.size() << ' '
            << (counted ? mergedWalks : -1) << ' ' << (counted ? plainWalks : -1) << std::endl;
  return a == b ? 0 : 1;
}
