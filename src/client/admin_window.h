#pragma once

// The Server Admin window of the in-game admin tool: panel, keybind and config toggle.

#include "client/admin_client.h"
#include "plugin_interface.h"

namespace AdminWindow
{
	void Init(IPluginSelf* self);       // registers the panel, the keybind and the Open toggle
	void Shutdown(IPluginSelf* self);   // unregisters them; call before the state model is freed

	// The panel's render callback. Reads only the state model's copy-out accessor.
	void Render(IModLoaderImGui* imgui);
	// Draws a copy of the client state without the client, for the statuses that need no action:
	// the read-only rules view of a player who is not an admin. Render runs the same code.
	void RenderForView(IModLoaderImGui* imgui, const AdminClient::View& view);
}
