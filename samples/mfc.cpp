// A dialog made with MFC, whose texts come from the resources in the ways that MFC has. The clean one has room for longer texts, and
// the planted one does not. "sheet" as the argument opens them as the pages of a property sheet.
#include <afxwin.h>
#include <afxcmn.h>
#include <afxdlgs.h>

#ifdef PLANTED
constexpr UINT form = 101;
#else
constexpr UINT form = 100;
#endif

// The texts that the program sets itself
void fill(CWnd& window)
{
    CString ready, pages, place;
    ready.LoadString(10);
    pages.Format(11, 14);               // the form of the text is a string of the resources
    AfxFormatString1(place, 12, L"3");
    window.SetDlgItemText(205, ready);
    window.SetDlgItemText(206, pages);
    window.SetDlgItemText(207, place);
}

class Form : public CDialog {
public:
    Form() : CDialog(form) {}

private:
    BOOL OnInitDialog() override
    {
        CDialog::OnInitDialog();
        fill(*this);
        return TRUE;
    }
};

class Page : public CPropertyPage {
public:
    Page() : CPropertyPage(form) {}

private:
    BOOL OnInitDialog() override
    {
        CPropertyPage::OnInitDialog();
        fill(*this);
        return TRUE;
    }
};

class App : public CWinApp {
    BOOL InitInstance() override
    {
        CWinApp::InitInstance();
        if (CString(m_lpCmdLine) == L"sheet") {
            Page page;
            CPropertySheet sheet(13);
            sheet.AddPage(&page);
            sheet.DoModal();
        } else {
            Form().DoModal();
        }
        return FALSE;
    }
} app;
