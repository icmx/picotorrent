#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <memory>
#include <vector>

#include "applicationoptions.hpp"

class wxSingleInstanceChecker;

namespace pt
{
class PersistenceManager;

class Application : public wxApp
{
public:
    Application();
    virtual ~Application();

    virtual bool OnCmdLineParsed(wxCmdLineParser& parser) override;
    virtual bool OnExceptionInMainLoop() override;
    virtual bool OnInit() override;
    virtual void OnInitCmdLine(wxCmdLineParser&) override;

private:
    bool ActivateOtherInstance();
    bool BecomeMainInstance();
    void WaitForPreviousInstance(long pid);

    pt::CommandLineOptions m_options;
    std::unique_ptr<PersistenceManager> m_persistence;
    std::unique_ptr<wxSingleInstanceChecker> m_singleInstance;
};
}
