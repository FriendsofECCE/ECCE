#ifndef BASICDOMPARSER_HH
#define BASICDOMPARSER_HH

#include <xercesc/dom/DOMDocument.hpp>
#include <xercesc/sax/InputSource.hpp>
  using namespace xercesc;

#include <iostream>
  using std::istream;
#include <string>
  using std::string;

#include "util/ParseException.H"

class SFile;
  

/**
 * BasicDOMParse is a wrapper around DOM document parser.  
 * This parser is non-validating and spits errors and warning to stdout.
 * That is about it.
 */
class BasicDOMParser 
{

  public:
    BasicDOMParser();
    virtual ~BasicDOMParser(); 

    DOMDocument* parse(const SFile& file, const bool& logErrors=true)
;
    DOMDocument* parse(istream& is, const bool& logErrors=true)
;
    DOMDocument* parse(const InputSource& is, const bool& logErrors=true)
;
    DOMDocument* parse(const string& data, const bool& logErrors=true)
;
    /// The document as the parser made it instead of a copy: for large answers
    /// that are only read. It keeps the encoding of its text, so a document
    /// that is written again comes from parse().
    DOMDocument* parseToRead(const string& data, const bool& logErrors=true)
;

  protected:

    BasicDOMParser(const BasicDOMParser& rhs);

    void initialize();
    DOMDocument* parse(const InputSource& is, const bool& logErrors, bool copy);

};

#endif 
