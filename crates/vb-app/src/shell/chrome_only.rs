//! The engine host the shell runs with until the WebKitGTK adapter is plugged in (task 5.7).
//!
//! It creates no web views: the core keeps its windows and tabs, and the chrome works, but no
//! page loads. A view therefore has no page and no before-unload handler, so closing one is
//! approved at once, and there is no browsing data to clear. It is not the simulated engine
//! (`vb-engine-sim`, tests only): it simulates nothing, and no result obtained with it is
//! evidence of engine behavior.

use super::engine::{
    AttachedWindow, EngineProvider, PreflightFailure, ShellEngine, ViewMessage, Waker,
    WindowSurface,
};
use crate::paths::DataDirs;
use vb_engine::{
    CreateView, DataKinds, DialogResponse, EngineError, EngineEvent, EngineHost, EnvKind, HostId,
    NavDecision, NavId, NewWindowResponse, PermissionDecision, Rect, RequestId, Url, ViewId,
};

/// Provides [`ChromeOnlyEngine`].
#[derive(Debug, Default)]
pub struct ChromeOnlyProvider;

impl EngineProvider for ChromeOnlyProvider {
    fn name(&self) -> &'static str {
        "chrome-only"
    }

    fn preflight(&self, _dirs: &DataDirs) -> Result<(), PreflightFailure> {
        Ok(())
    }

    fn create(&self, _dirs: &DataDirs) -> Result<Box<dyn ShellEngine>, EngineError> {
        Ok(Box::new(ChromeOnlyEngine::default()))
    }
}

/// An engine host without web views (see the module documentation).
#[derive(Default)]
pub struct ChromeOnlyEngine {
    next_view: u64,
    next_request: u64,
    events: Vec<EngineEvent>,
    waker: Option<Waker>,
}

impl std::fmt::Debug for ChromeOnlyEngine {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("ChromeOnlyEngine")
            .field("views", &self.next_view)
            .finish_non_exhaustive()
    }
}

impl ChromeOnlyEngine {
    fn report(&mut self, event: EngineEvent) {
        self.events.push(event);
        if let Some(w) = &self.waker {
            w();
        }
    }
}

impl EngineHost for ChromeOnlyEngine {
    fn create_view(&mut self, _req: CreateView) -> Result<ViewId, EngineError> {
        self.next_view += 1;
        Ok(ViewId(self.next_view))
    }
    fn close_view(&mut self, _view: ViewId) {}
    fn request_close(&mut self, view: ViewId) {
        self.report(EngineEvent::CloseApproved { view });
    }
    fn navigate(&mut self, _view: ViewId, _url: &Url) -> Result<(), EngineError> {
        Ok(())
    }
    fn decide_navigation(&mut self, _view: ViewId, _nav: NavId, _decision: NavDecision) {}
    fn go_back(&mut self, _view: ViewId) {}
    fn go_forward(&mut self, _view: ViewId) {}
    fn reload(&mut self, _view: ViewId, _bypass_cache: bool) {}
    fn stop(&mut self, _view: ViewId) {}
    fn set_visible(&mut self, _view: ViewId, _visible: bool) {}
    fn focus_view(&mut self, _view: ViewId) {}
    fn set_bounds(&mut self, _host: HostId, _rect: Rect) {}
    fn respond_new_window(&mut self, _request: RequestId, _response: NewWindowResponse) {}
    fn respond_permission(&mut self, _request: RequestId, _decision: PermissionDecision) {}
    fn respond_dialog(&mut self, _request: RequestId, _response: DialogResponse) {}
    fn respond_external_scheme(&mut self, _request: RequestId, _launch: bool) {}
    fn allow_certificate(&mut self, _host: &str) {}
    fn terminate_renderer(&mut self, _view: ViewId) {}
    fn recreate_environment(&mut self, _env: EnvKind) -> Result<(), EngineError> {
        Ok(())
    }
    fn exit_fullscreen(&mut self, _view: ViewId) {}
    fn set_content_languages(&mut self, _tags: &[String]) {}
    fn set_reputation_checking(&mut self, _enabled: bool) {}
    fn clear_browsing_data(&mut self, _kinds: DataKinds, _since: Option<i64>) -> RequestId {
        self.next_request += 1;
        let request = RequestId(self.next_request);
        self.report(EngineEvent::BrowsingDataCleared { request });
        request
    }
    fn take_events(&mut self) -> Vec<EngineEvent> {
        std::mem::take(&mut self.events)
    }
}

impl ShellEngine for ChromeOnlyEngine {
    fn set_waker(&mut self, waker: Waker) {
        self.waker = Some(waker);
    }
    fn attach_window(
        &mut self,
        _host: HostId,
        _surface: &WindowSurface,
    ) -> Result<AttachedWindow, EngineError> {
        Ok(AttachedWindow::default())
    }
    fn detach_window(&mut self, _host: HostId) {}
    fn take_view_messages(&mut self) -> Vec<ViewMessage> {
        Vec::new()
    }
    fn post_to_view(&mut self, _view: ViewId, _json: &str) {}
    fn deliver_event(&mut self, _host: HostId, _json: &str) {}
}
