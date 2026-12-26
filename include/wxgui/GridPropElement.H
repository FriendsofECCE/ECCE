/**
 * @file
 *
 *
 */
#ifndef GRIDPROPELEMENT_HH
#define GRIDPROPELEMENT_HH


#include <memory>

#include "dsm/Resource.H"
#include "dsm/ResourceProperty.H"

#include "util/InvalidException.H"

#include "wxgui/GridElement.H"


class GridPropElement : public GridElement 
{
  public:

    GridPropElement(Resource *resource, 
                    ResourceProperty *property);

    virtual ~GridPropElement();

    virtual wxGridCellAttr *getAttributes();

    /** 0 once the calculation of this row is gone (removed or replaced). */
    virtual Resource *getResource() const;

  protected:

    virtual wxString getResourceIconValue();

    Resource *p_resource;   // through getResource() only: it can be deleted
    std::weak_ptr<const void> p_life;

};

#endif

