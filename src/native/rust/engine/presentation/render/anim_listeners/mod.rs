//! Anim listeners: an animation's waiting listeners are served by the simulation only, never by a drawing. Setting
//! an animation's state serves the listeners waiting for it, which can rebuild a station's walk mesh; a client that
//! draws or caches an object sets its states too, so it alone could serve them. Calls from the client's own parts
//! of the frame, or under a cache build, leave the listeners waiting. The arm stays C (c_kept.h).
//! History: docs/native/history/anim_listeners.md.
mod c_api;
mod cache_find;
mod context_find;
mod hook_restore;
mod lua_export;
mod owner_find;
mod serve_resolve;
mod served_write;
mod state;
mod status_write;
mod types;
mod watch_write;
