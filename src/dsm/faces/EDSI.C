#include "dsm/EDSI.H"
#include "util/LiveCount.H"

EDSI::EDSI() 
{
  LiveCount::add("EDSI", 1);
}

EDSI::EDSI(const EcceURL& url) 
{
  LiveCount::add("EDSI", 1);
  p_url = url;       
}

EDSI::EDSI(const EDSI& rhs) 
{
  LiveCount::add("EDSI", 1);
  p_url = rhs.p_url;
  // Not copying message stack
}

EDSI::~EDSI() 
{
  LiveCount::add("EDSI", -1);
}

EcceURL EDSI::getURL() const
{
  return p_url; 
}

void EDSI::setURL(const EcceURL & url) 
{
  p_url = url;
}
