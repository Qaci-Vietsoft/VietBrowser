//! WebKitGTK signals mapped to [`EngineEvent`]s (design D4 event mapping).
//!
//! Handlers hold a weak reference to the engine state and the view id; a view that is no longer
//! in the state (closed, or its environment failed) reports nothing.

use super::{ActionInfo, Inner, NewWindow, PopupState, Verdict, tls, update_weak};
use crate::policy::{self, NavType};
use gtk::gdk;
use gtk::prelude::*;
use std::cell::RefCell;
use std::rc::{Rc, Weak};
use vb_engine::{
    CertErrorKind, EngineEvent, EnvKind, KeyPress, MixedContent, NavId, NavOutcome, NetError,
    PermissionKind, RendererFailure, RequestId, ScriptDialogKind, Shortcut, Url, ViewId,
};
use vb_security::events::SecurityEvent;
use vb_security::url_policy::{Decision, Frame as PolicyFrame, Initiator, decide_url};
use webkit2gtk::{
    DownloadExt, FaviconDatabaseExt, NavigationPolicyDecision, NavigationPolicyDecisionExt,
    PermissionRequestExt, PolicyDecisionExt, PolicyDecisionType, ResponsePolicyDecision,
    ResponsePolicyDecisionExt, URIRequestExt, URIResponseExt, UserMediaPermissionRequestExt,
    WebContextExt, WebResourceExt, WebView, WebViewExt, WebsiteDataManagerExt, WebsiteDataTypes,
};

type Shared = Weak<RefCell<Inner>>;

fn s(g: Option<glib::GString>) -> Option<String> {
    g.map(|g| g.to_string())
}

/// Context-level signals of the current content context (downloads).
pub(super) fn connect_context(rc: &Rc<RefCell<Inner>>) {
    let ctx = rc.borrow().content.context.clone();
    let weak = Rc::downgrade(rc);
    ctx.connect_download_started(move |_, download| {
        let w = weak.clone();
        download.connect_decide_destination(move |dl, suggested| {
            let name = policy::safe_file_name(suggested);
            let target = update_weak(&w, |inner| {
                let dir = inner.downloads_dir.clone();
                let view = dl.web_view().and_then(|web| inner.view_of(&web));
                (dir, view)
            });
            let Some((dir, view)) = target else {
                dl.cancel();
                return true;
            };
            if let Err(e) = std::fs::create_dir_all(&dir) {
                eprintln!(
                    "vb-engine-webkitgtk: download directory {}: {e}",
                    dir.display()
                );
                dl.cancel();
                return true;
            }
            let path = policy::unique_path(&dir, &name);
            let file_name = path
                .file_name()
                .map(|n| n.to_string_lossy().into_owned())
                .unwrap_or(name);
            dl.set_allow_overwrite(false);
            match glib::filename_to_uri(&path, None) {
                Ok(uri) => dl.set_destination(&uri),
                Err(_) => {
                    dl.cancel();
                    return true;
                }
            }
            if let Some(view) = view {
                update_weak(&w, |inner| {
                    if inner.views.contains_key(&view) {
                        inner.emit(EngineEvent::DownloadStarting { view, file_name });
                    }
                });
            }
            true
        });
    });
}

/// Every signal of one view.
pub(super) fn connect_view(me: &Shared, id: ViewId, web: &WebView) {
    let w = me.clone();
    web.connect_decide_policy(move |_, decision, kind| on_decide_policy(&w, id, decision, kind));

    let w = me.clone();
    web.connect_load_changed(move |web, event| {
        use webkit2gtk::LoadEvent as L;
        let uri = s(web.uri());
        match event {
            L::Started => {
                update_weak(&w, |i| i.load_started(id, uri));
            }
            L::Redirected => {
                update_weak(&w, |i| i.load_redirected(id, uri));
            }
            L::Committed => {
                let info = tls::security_info(web);
                let (back, forward) = (web.can_go_back(), web.can_go_forward());
                update_weak(&w, |i| {
                    i.committed(id, uri, info);
                    i.history_changed(id, back, forward);
                });
            }
            L::Finished => {
                update_weak(&w, |i| i.finished(id));
            }
            _ => {}
        }
    });

    let w = me.clone();
    web.connect_load_failed(move |_, _, _, err| {
        let (domain, code) = (err.domain().as_str().to_string(), err.code());
        update_weak(&w, |i| i.failed(id, &domain, code));
        // The browser shows its own error page; WebKit's must not appear.
        true
    });

    let w = me.clone();
    web.connect_load_failed_with_tls_errors(move |_, uri, cert, flags| {
        on_main_tls_error(&w, id, uri, cert, flags.bits());
        true
    });

    let w = me.clone();
    web.connect_uri_notify(move |web| {
        let uri = s(web.uri());
        let loading = web.is_loading();
        let (back, forward) = (web.can_go_back(), web.can_go_forward());
        update_weak(&w, |i| {
            i.uri_changed(id, uri, loading, false);
            i.history_changed(id, back, forward);
        });
    });

    let w = me.clone();
    web.connect_estimated_load_progress_notify(move |web| {
        let progress = web.estimated_load_progress();
        update_weak(&w, |i| i.progress_changed(id, progress));
    });

    let w = me.clone();
    web.connect_title_notify(move |web| {
        let title = s(web.title()).unwrap_or_default();
        update_weak(&w, |i| {
            let Some(v) = i.views.get_mut(&id) else {
                return;
            };
            if v.title.as_deref() == Some(title.as_str()) || (v.renderer_gone && title.is_empty()) {
                return;
            }
            v.title = Some(title.clone());
            i.emit(EngineEvent::TitleChanged { view: id, title });
        });
    });

    let w = me.clone();
    web.connect_favicon_notify(move |web| {
        let url = web
            .uri()
            .and_then(|page| web.context()?.favicon_database()?.favicon_uri(&page))
            .and_then(|u| Url::parse(&u).ok());
        update_weak(&w, |i| {
            let Some(v) = i.views.get_mut(&id) else {
                return;
            };
            if v.favicon.as_ref() == Some(&url) {
                return;
            }
            v.favicon = Some(url.clone());
            i.emit(EngineEvent::FaviconChanged { view: id, url });
        });
    });

    if let Some(list) = web.back_forward_list() {
        let w = me.clone();
        let web_ref = web.downgrade();
        // `changed` is not bound in webkit2gtk-rs (its list argument).
        list.connect_local("changed", false, move |_| {
            let web = web_ref.upgrade()?;
            let (back, forward) = (web.can_go_back(), web.can_go_forward());
            // A same-document history move the browser asked for changes no `uri`: WebKit set
            // it when the move was requested. The history list tells.
            let (uri, loading) = (s(web.uri()), web.is_loading());
            update_weak(&w, |i| {
                i.uri_changed(id, uri, loading, true);
                i.history_changed(id, back, forward);
            });
            None
        });
    }

    let w = me.clone();
    web.connect_create(move |parent, action| on_create(&w, id, parent, action));

    let w = me.clone();
    web.connect_close(move |_| {
        update_weak(&w, |i| {
            let Some(v) = i.views.get_mut(&id) else {
                return;
            };
            if std::mem::take(&mut v.close_requested) {
                i.emit(EngineEvent::CloseApproved { view: id });
            }
        });
    });

    let w = me.clone();
    web.connect_script_dialog(move |web, dialog| {
        use webkit2gtk::ScriptDialogType as T;
        let message = s(dialog.message()).unwrap_or_default();
        let origin = policy::origin_of(&s(web.uri()).unwrap_or_default());
        let kind = dialog.dialog_type();
        let default_text =
            (kind == T::Prompt).then(|| s(dialog.prompt_get_default_text()).unwrap_or_default());
        let known = update_weak(&w, |i| {
            if !i.views.contains_key(&id) {
                return false;
            }
            let request = RequestId(i.next());
            i.dialogs.insert(request, (id, dialog.clone()));
            let event = match kind {
                T::BeforeUnloadConfirm => EngineEvent::BeforeUnloadDialog { view: id, request },
                _ => EngineEvent::ScriptDialog {
                    view: id,
                    request,
                    kind: match (kind, default_text) {
                        (T::Confirm, _) => ScriptDialogKind::Confirm,
                        (T::Prompt, Some(default_text)) => {
                            ScriptDialogKind::Prompt { default_text }
                        }
                        _ => ScriptDialogKind::Alert,
                    },
                    origin,
                    message,
                },
            };
            i.emit(event);
            true
        })
        .unwrap_or(false);
        if !known {
            dialog.close();
        }
        // Handled: WebKit shows no dialog; the script waits until the core answers.
        true
    });

    let w = me.clone();
    web.connect_permission_request(move |web, req| {
        let kind = permission_kind(req);
        let origin = policy::origin_of(&s(web.uri()).unwrap_or_default());
        let known = update_weak(&w, |i| {
            if !i.views.contains_key(&id) {
                return false;
            }
            let request = RequestId(i.next());
            i.permissions.insert(request, (id, req.clone()));
            // WebKitGTK gives no requesting origin (finding P1): the page's origin is reported.
            i.emit(EngineEvent::PermissionRequested {
                view: id,
                request,
                origin,
                embedding_origin: None,
                kind,
            });
            true
        })
        .unwrap_or(false);
        if !known {
            req.deny();
        }
        true
    });

    // navigator.permissions.query is answered with the denial (finding S7; not bound in
    // webkit2gtk-rs). WebKit 2.50 itself reports a "denied" answer to pages as "prompt" for most
    // kinds (an anti-fingerprinting rule in the UI process), so pages see "prompt", never
    // "granted" (checked at L3).
    web.connect_local("query-permission-state", false, |args| {
        let handled = args.get(1).is_some_and(super::ffi::deny_permission_query);
        Some(handled.to_value())
    });

    let w = me.clone();
    web.connect_web_process_terminated(move |_, reason| {
        use webkit2gtk::WebProcessTerminationReason as R;
        update_weak(&w, |i| {
            let Some(v) = i.views.get_mut(&id) else {
                return;
            };
            let ours = std::mem::take(&mut v.terminated_by_us) || reason == R::TerminatedByApi;
            v.renderer_gone = true;
            v.unresponsive = false;
            v.swallowed_keys.clear();
            if v.main.is_some() {
                i.cancel_main(id);
            }
            let subs: Vec<NavId> = i
                .subframes
                .iter()
                .filter(|(_, (vid, _))| *vid == id)
                .map(|(n, _)| *n)
                .collect();
            for n in subs {
                i.subframes.remove(&n);
            }
            i.dialogs.retain(|_, (vid, _)| *vid != id);
            i.permissions.retain(|_, (vid, _)| *vid != id);
            if !ours {
                i.emit(EngineEvent::RendererFailed {
                    view: id,
                    kind: RendererFailure::Crashed,
                });
            }
        });
    });

    let w = me.clone();
    web.connect_is_web_process_responsive_notify(move |web| {
        let responsive = web.is_web_process_responsive();
        update_weak(&w, |i| {
            let Some(v) = i.views.get_mut(&id) else {
                return;
            };
            if responsive == !v.unresponsive {
                return;
            }
            v.unresponsive = !responsive;
            i.emit(if responsive {
                EngineEvent::RendererResponsive { view: id }
            } else {
                EngineEvent::RendererFailed {
                    view: id,
                    kind: RendererFailure::Unresponsive,
                }
            });
        });
    });

    let w = me.clone();
    web.connect_enter_fullscreen(move |_| {
        set_fullscreen(&w, id, true);
        // Not handled: WebKit fullscreens the toplevel window and completes the page's request
        // (returning TRUE would refuse the request).
        false
    });
    let w = me.clone();
    web.connect_leave_fullscreen(move |_| {
        set_fullscreen(&w, id, false);
        false
    });

    let w = me.clone();
    web.connect_resource_load_started(move |web, resource, request| {
        on_resource(&w, id, web, resource, s(request.uri()));
    });

    let w = me.clone();
    web.connect_key_press_event(move |web, ev| {
        let press = key_press(web, ev);
        let Some(shortcut) = Shortcut::for_key(&press) else {
            return glib::Propagation::Proceed;
        };
        let code = ev.hardware_keycode();
        let known = update_weak(&w, |i| {
            let Some(v) = i.views.get_mut(&id) else {
                return false;
            };
            v.swallowed_keys.insert(code);
            i.emit(EngineEvent::ShortcutPressed { view: id, shortcut });
            true
        })
        .unwrap_or(false);
        if known {
            // Taken before the page: WebKit never sees the key.
            glib::Propagation::Stop
        } else {
            glib::Propagation::Proceed
        }
    });
    let w = me.clone();
    web.connect_key_release_event(move |_, ev| {
        let code = ev.hardware_keycode();
        let swallowed = update_weak(&w, |i| {
            i.views
                .get_mut(&id)
                .is_some_and(|v| v.swallowed_keys.remove(&code))
        })
        .unwrap_or(false);
        if swallowed {
            glib::Propagation::Stop
        } else {
            glib::Propagation::Proceed
        }
    });

    // No WebKit notifications or HTTP authentication dialogs in the foundation.
    web.connect_show_notification(|_, _| true);
    web.connect_authenticate(|_, req| {
        use webkit2gtk::AuthenticationRequestExt;
        req.cancel();
        true
    });
}

fn on_decide_policy(
    w: &Shared,
    id: ViewId,
    decision: &webkit2gtk::PolicyDecision,
    kind: PolicyDecisionType,
) -> bool {
    let verdict = match kind {
        PolicyDecisionType::NavigationAction | PolicyDecisionType::NewWindowAction => {
            let Some(mut action) = decision
                .downcast_ref::<NavigationPolicyDecision>()
                .and_then(|d| d.navigation_action())
            else {
                decision.ignore();
                return true;
            };
            use webkit2gtk::NavigationType as N;
            let info = ActionInfo {
                uri: action
                    .request()
                    .and_then(|r| s(r.uri()))
                    .unwrap_or_default(),
                nav_type: match action.navigation_type() {
                    N::LinkClicked => NavType::LinkClicked,
                    N::FormSubmitted => NavType::FormSubmitted,
                    N::BackForward => NavType::BackForward,
                    N::Reload => NavType::Reload,
                    N::FormResubmitted => NavType::FormResubmitted,
                    _ => NavType::Other,
                },
                gesture: action.is_user_gesture(),
                redirect: action.is_redirect(),
                new_window: kind == PolicyDecisionType::NewWindowAction,
            };
            update_weak(w, |i| i.navigation_action(id, decision, &info))
        }
        PolicyDecisionType::Response => {
            let Some(rd) = decision.downcast_ref::<ResponsePolicyDecision>() else {
                decision.ignore();
                return true;
            };
            let attachment = rd
                .response()
                .and_then(|r| r.http_headers())
                .and_then(|h| h.one("Content-Disposition"))
                .is_some_and(|d| {
                    d.trim_start()
                        .to_ascii_lowercase()
                        .starts_with("attachment")
                });
            let download = attachment || !rd.is_mime_type_supported();
            let main = rd.is_main_frame_main_resource();
            let uri = rd.request().and_then(|r| s(r.uri()));
            update_weak(w, |i| i.response(id, decision, main, uri, download))
        }
        _ => Some(Verdict::Use),
    };
    match verdict.unwrap_or(Verdict::Ignore) {
        Verdict::Hold => {}
        Verdict::Use => decision.use_(),
        Verdict::Ignore => decision.ignore(),
        Verdict::Download => decision.download(),
    }
    true
}

fn on_create(
    w: &Shared,
    id: ViewId,
    parent: &WebView,
    action: &webkit2gtk::NavigationAction,
) -> Option<gtk::Widget> {
    let action = action.clone();
    let uri = action
        .request()
        .and_then(|r| s(r.uri()))
        .filter(|u| !u.is_empty())
        .unwrap_or_else(|| "about:blank".into());
    let gesture = action.is_user_gesture();
    let create = update_weak(w, |i| {
        let env = i.views.get(&id)?.env;
        let url = Url::parse(&uri).ok()?;
        if env == EnvKind::Chrome {
            // Internal pages never open windows of their own.
            i.log_blocked(env, &uri, "internal_page_new_window");
            return None;
        }
        match decide_url(&url, Initiator::WebContent, PolicyFrame::TopLevel) {
            Decision::Allow => {}
            Decision::External { .. } => {
                i.report_external(id, &uri, gesture);
                return None;
            }
            Decision::Block(r) => {
                i.log_blocked(env, &uri, r.as_str());
                return None;
            }
            Decision::Internal(_) => {
                i.log_blocked(env, &uri, "internal_from_content");
                return None;
            }
        }
        if !gesture {
            // Finding A7: refused here (window.open returns null) and reported, so the core can
            // show the blocked-popup indicator; its answer is a formality.
            let request = RequestId(i.next());
            i.new_windows.insert(request, NewWindow::Refused);
            i.emit(EngineEvent::NewWindowRequested {
                view: id,
                request,
                url,
                user_gesture: false,
            });
            return None;
        }
        Some(url)
    })
    .flatten()?;
    // The related view shares the opener's web process (opener relationship) and inherits its
    // settings and its empty user content manager.
    let popup = WebView::builder().related_view(parent).build();
    update_weak(w, |i| {
        let request = RequestId(i.next());
        let pid = i.register_view(popup.clone(), EnvKind::Content);
        if let Some(v) = i.views.get_mut(&pid) {
            v.popup = Some(PopupState {
                request,
                allowed: false,
                held: None,
            });
        }
        i.new_windows.insert(request, NewWindow::Pending(pid));
        i.emit(EngineEvent::NewWindowRequested {
            view: id,
            request,
            url: create,
            user_gesture: true,
        });
    })?;
    Some(popup.upcast())
}

fn permission_kind(req: &webkit2gtk::PermissionRequest) -> PermissionKind {
    if let Some(um) = req.downcast_ref::<webkit2gtk::UserMediaPermissionRequest>() {
        return if um.is_for_video_device() {
            PermissionKind::Camera
        } else if um.is_for_audio_device() {
            PermissionKind::Microphone
        } else {
            PermissionKind::Other
        };
    }
    match req.type_().name() {
        "WebKitGeolocationPermissionRequest" => PermissionKind::Geolocation,
        "WebKitNotificationPermissionRequest" => PermissionKind::Notifications,
        "WebKitClipboardPermissionRequest" => PermissionKind::ClipboardRead,
        _ => PermissionKind::Other,
    }
}

fn set_fullscreen(w: &Shared, id: ViewId, fullscreen: bool) {
    update_weak(w, |i| {
        let Some(host) = i.views.get(&id).and_then(|v| v.host) else {
            return;
        };
        if let Some(h) = i.hosts.get(&host) {
            h.layout.borrow_mut().fullscreen = fullscreen;
            let overlay = h.overlay.clone();
            i.op(move || overlay.queue_resize());
        }
        i.emit(EngineEvent::FullscreenChanged {
            view: id,
            fullscreen,
        });
    });
}

fn on_resource(
    w: &Shared,
    id: ViewId,
    web: &WebView,
    resource: &webkit2gtk::WebResource,
    uri: Option<String>,
) {
    let Some(uri) = uri else {
        return;
    };
    let page = s(web.uri()).unwrap_or_default();
    // Passive mixed content (finding P2: `insecure-content-detected` is no longer emitted). WebKit
    // blocks active mixed content before any request.
    if page.starts_with("https://") && (uri.starts_with("http://") || uri.starts_with("ws://")) {
        let w2 = w.clone();
        let doc = Url::parse(&page).ok();
        resource.connect_finished(move |_| {
            update_weak(&w2, |i| i.mixed_content(id, doc.as_ref()));
        });
    }
    let w2 = w.clone();
    let web_ref = web.downgrade();
    resource.connect_failed_with_tls_errors(move |res, cert, flags| {
        let is_main = web_ref
            .upgrade()
            .and_then(|web| web.main_resource())
            .is_some_and(|m| &m == res);
        if !is_main {
            on_subresource_tls_error(&w2, id, s(res.uri()), cert, flags.bits());
        }
    });
}

fn kind_name(k: CertErrorKind) -> &'static str {
    match k {
        CertErrorKind::Expired => "expired",
        CertErrorKind::NotYetValid => "not_yet_valid",
        CertErrorKind::UntrustedIssuer => "untrusted_issuer",
        CertErrorKind::HostnameMismatch => "hostname_mismatch",
        CertErrorKind::Revoked => "revoked",
        CertErrorKind::Invalid => "invalid",
    }
}

/// Looks up whether `host` has an HSTS policy in the content environment, then calls `done`
/// with `Some(known)`, or `None` when the lookup fails.
fn lookup_hsts(w: &Shared, host: String, done: impl FnOnce(&mut Inner, Option<bool>) + 'static) {
    let Some(data) = update_weak(w, |i| i.content.data.clone()) else {
        return;
    };
    let w = w.clone();
    data.fetch(
        WebsiteDataTypes::HSTS_CACHE,
        None::<&gio::Cancellable>,
        move |res| {
            let known = res.ok().map(|list| {
                let names: Vec<String> = list.iter().filter_map(|d| s(d.name())).collect();
                policy::hsts_known(&host, &names)
            });
            update_weak(&w, |i| done(i, known));
        },
    );
}

fn on_main_tls_error(w: &Shared, id: ViewId, uri: &str, cert: &gio::TlsCertificate, flags: u32) {
    let kind = policy::cert_error_kind(flags);
    let Some(host) = policy::host_of(uri) else {
        return;
    };
    let Ok(url) = Url::parse(uri) else {
        return;
    };
    let nav = update_weak(w, |i| {
        i.certificates.insert(host.clone(), cert.clone());
        i.sink.record(SecurityEvent::CertificateError {
            host: host.clone(),
            error: kind_name(kind),
        });
        let v = i.views.get_mut(&id)?;
        let m = v.main.as_mut()?;
        m.tls_failed = true;
        v.held_events.get_or_insert_with(Vec::new);
        Some(m.nav)
    })
    .flatten();
    let Some(nav) = nav else {
        return;
    };
    let h = host.clone();
    lookup_hsts(w, host, move |i, is_hsts| {
        let Some(v) = i.views.get_mut(&id) else {
            return;
        };
        let held = v.held_events.take().unwrap_or_default();
        if v.main.as_ref().is_some_and(|m| m.nav == nav) {
            v.main = None;
        }
        i.emit(EngineEvent::CertificateError {
            view: id,
            nav: Some(nav),
            url,
            host: h,
            error: kind,
            is_hsts,
            top_level: true,
        });
        i.emit(EngineEvent::NavigationCompleted {
            view: id,
            nav,
            outcome: NavOutcome::Failed(NetError::Certificate),
        });
        for e in held {
            i.emit(e);
        }
    });
}

fn on_subresource_tls_error(
    w: &Shared,
    id: ViewId,
    uri: Option<String>,
    cert: &gio::TlsCertificate,
    flags: u32,
) {
    let Some(uri) = uri else { return };
    let (Some(host), Ok(url)) = (policy::host_of(&uri), Url::parse(&uri)) else {
        return;
    };
    let kind = policy::cert_error_kind(flags);
    update_weak(w, |i| {
        i.certificates.insert(host.clone(), cert.clone());
    });
    let h = host.clone();
    lookup_hsts(w, host, move |i, is_hsts| {
        if !i.views.contains_key(&id) {
            return;
        }
        i.emit(EngineEvent::CertificateError {
            view: id,
            nav: None,
            url,
            host: h,
            error: kind,
            is_hsts,
            top_level: false,
        });
    });
}

fn key_press(web: &WebView, ev: &gdk::EventKey) -> KeyPress {
    let state = ev.state();
    let keyval = *ev.keyval();
    let mut key = policy::key_of(keyval);
    if key == vb_engine::Key::Other && keyval > 0xff {
        // A non-Latin layout: use the key's character in the first (Latin) group.
        let display = web.display();
        if let Some(keymap) = gdk::Keymap::for_display(&display)
            && let Some((latin, ..)) =
                keymap.translate_keyboard_state(u32::from(ev.hardware_keycode()), state, 0)
        {
            key = policy::key_of(latin);
        }
    }
    KeyPress {
        key,
        ctrl: state.contains(gdk::ModifierType::CONTROL_MASK),
        shift: state.contains(gdk::ModifierType::SHIFT_MASK),
        alt: state.contains(gdk::ModifierType::MOD1_MASK),
        meta: state.intersects(gdk::ModifierType::SUPER_MASK | gdk::ModifierType::META_MASK),
    }
}

impl Inner {
    fn mixed_content(&mut self, id: ViewId, doc: Option<&Url>) {
        let Some(v) = self.views.get_mut(&id) else {
            return;
        };
        let Some((url, info)) = v.security.as_mut() else {
            return;
        };
        if Some(&*url) != doc || info.mixed_content != MixedContent::None {
            return;
        }
        info.mixed_content = MixedContent::Displayed;
        let (url, info) = (url.clone(), info.clone());
        self.emit(EngineEvent::SecurityStateChanged {
            view: id,
            url,
            info,
        });
    }
}
