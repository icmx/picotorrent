#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <memory>
#include <string>

#include <wx/persist.h>

namespace pt
{
namespace Core
{
    class Database;
}

class PersistenceManager : public wxPersistenceManager
{
public:
    PersistenceManager(std::shared_ptr<Core::Database> db);
    virtual ~PersistenceManager();

    virtual bool RestoreValue(const wxPersistentObject& who, const wxString& name, bool* value) override;

    virtual bool RestoreValue(const wxPersistentObject& who, const wxString& name, int* value) override;

    virtual bool RestoreValue(const wxPersistentObject& who, const wxString& name, long* value) override;

    virtual bool RestoreValue(const wxPersistentObject& who, const wxString& name, wxString* value) override;

    virtual bool SaveValue(const wxPersistentObject& who, const wxString& name, bool value) override;

    virtual bool SaveValue(const wxPersistentObject& who, const wxString& name, int value) override;

    virtual bool SaveValue(const wxPersistentObject& who, const wxString& name, long value) override;

    virtual bool SaveValue(const wxPersistentObject& who, const wxString& name, wxString value) override;

private:
    std::string GetKey(const wxPersistentObject& who, const wxString& name);
    void SaveValue(std::string const& key, std::string const& value);

    std::shared_ptr<Core::Database> m_db;
};
}
