/**
 * @file
 *
 *  A label that wraps to the width of the page it stands on.  A plain
 *  wxStaticText wrapped at a fixed width makes that width the least the
 *  window can have; this one asks for little and is wrapped again whenever
 *  the page is resized.
 *
 *  Add it with Expand() (or a proportion in a horizontal sizer), and call
 *  flow() from the page's size event, before the page is laid out.
 */
#ifndef FLOWTEXT_HH
#define FLOWTEXT_HH

#include "wx/stattext.h"

class FlowText : public wxStaticText
{
    public:
        /// `inset`: how much narrower than the page the label's place is.
        FlowText(wxWindow* parent, const wxString& text, int inset = 0)
            : wxStaticText(parent, wxID_ANY, text), p_text(text),
              p_inset(inset), p_width(0)
        { rewrap(); }

        /// The text without the line breaks the wrapping put in.
        const wxString& text() const { return p_text; }

        void setText(const wxString& text) { p_text = text; rewrap(); }

        void setFont(const wxFont& font) { this->SetFont(font); rewrap(); }

        void flow(int pageWidth)
        {
            int w = wxMax(pageWidth - p_inset, FromDIP(120));
            if (w != p_width)
            {
                p_width = w;
                rewrap();
            }
        }

    private:
        void rewrap()
        {
            this->SetMinSize(wxDefaultSize);
            this->SetLabelText(p_text);
            this->Wrap(p_width > 0 ? p_width : FromDIP(360));
            this->InvalidateBestSize();
            wxSize best = this->GetBestSize();
            this->SetMinSize(wxSize(wxMin(best.x, FromDIP(120)), best.y));
        }

        wxString p_text;
        int p_inset, p_width;
};

#endif
