#pragma once

#include <memory>

class wxWindow;

namespace pt
{
namespace Core
{
    class Configuration;
}
namespace UI
{
    // Looks for a newer release at update_checks.url. A forced check (from the
    // menu) also says when there is no update and shows an ignored version.
    void CheckForUpdate(wxWindow* parent, std::shared_ptr<Core::Configuration> cfg, bool force);
}
}
