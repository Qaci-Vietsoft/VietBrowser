//! Browser shortcuts pressed while a tab's web view has keyboard focus (browser-shell "Keyboard
//! shortcuts", design D2).
//!
//! The chrome handles its shortcuts itself while it has focus (`ui/src/chrome/shortcuts.ts`).
//! While a web view (web content or an internal page) has focus, the engine adapter takes the
//! reserved keys before the page ([`vb_engine::Shortcut::for_key`]) and reports
//! [`EngineEvent::ShortcutPressed`](vb_engine::EngineEvent::ShortcutPressed). This table turns
//! the shortcut into what the chrome does for the same key: the same protocol command for the
//! window, carried out by the same handler, or keyboard focus handed back to the chrome with
//! `focus.chrome` (F6, Shift+F6, Ctrl+L, Alt+D, and the omnibox of a tab opened with Ctrl+T).
//!
//! The view only names the window. As in the chrome, tab actions apply to the window's active
//! tab, which is the tab whose view has focus unless an earlier shortcut in the same batch of
//! engine events switched tabs.

use super::Core;
use crate::router::CommandHandler;
use crate::settings::PrefsBackend;
use vb_engine::{EngineHost, Shortcut};
use vb_protocol::{
    ChromeFocusRegion, Command, Empty, Event, FocusChrome, NavReload, TabCreate, TabId, TabRef,
    WindowId, WindowRef,
};
use vb_security::{CallerContext, Zone};

/// One thing a shortcut does.
#[derive(Debug, Clone, PartialEq)]
pub enum Step {
    /// Carry out this command as the window's chrome sends it for the same shortcut.
    Command(Command),
    /// Hand keyboard focus to a region of the window's chrome (`focus.chrome`).
    FocusChrome {
        /// Where focus goes.
        region: ChromeFocusRegion,
        /// Whether the omnibox text is selected.
        select_all: bool,
    },
}

/// The state of the window a shortcut acts on.
#[derive(Debug, Clone, Copy)]
pub struct Target<'a> {
    /// The window.
    pub window: WindowId,
    /// Its tabs in strip order.
    pub tabs: &'a [TabId],
    /// Its active tab.
    pub active: TabId,
    /// Whether back is available in the active tab (as the chrome shows it).
    pub can_back: bool,
    /// Whether forward is available in the active tab.
    pub can_forward: bool,
}

/// What `shortcut` does in `target`, in order; nothing when there is nothing to do (no other
/// tab, no such tab index, no history entry).
pub fn steps(shortcut: Shortcut, target: &Target<'_>) -> Vec<Step> {
    use Shortcut as S;
    let window = target.window;
    let active = TabRef {
        window_id: window,
        tab_id: target.active,
    };
    let command = |c: Command| vec![Step::Command(c)];
    let focus = |region: ChromeFocusRegion, select_all: bool| {
        vec![Step::FocusChrome { region, select_all }]
    };
    let activate = |tab: Option<&TabId>| match tab {
        Some(&tab_id) if tab_id != target.active => command(Command::TabActivate(TabRef {
            window_id: window,
            tab_id,
        })),
        _ => Vec::new(),
    };
    let reload = |bypass_cache: bool| {
        command(Command::NavReload(NavReload {
            window_id: window,
            tab_id: target.active,
            bypass_cache,
        }))
    };
    let index = target.tabs.iter().position(|t| *t == target.active);
    let count = target.tabs.len();
    match shortcut {
        S::NewTab => vec![
            Step::Command(Command::TabCreate(TabCreate {
                window_id: window,
                after_tab_id: None,
                url: None,
            })),
            Step::FocusChrome {
                region: ChromeFocusRegion::Omnibox,
                select_all: true,
            },
        ],
        S::CloseTab => command(Command::TabClose(active)),
        S::ReopenClosedTab => command(Command::TabReopenClosed(WindowRef { window_id: window })),
        S::NextTab => activate(index.and_then(|i| target.tabs.get((i + 1) % count))),
        S::PreviousTab => activate(index.and_then(|i| target.tabs.get((i + count - 1) % count))),
        S::SelectTab(i) => activate(target.tabs.get(usize::from(i))),
        S::LastTab => activate(target.tabs.last()),
        S::NewWindow => command(Command::WindowNew(Empty {})),
        S::FocusOmnibox => focus(ChromeFocusRegion::Omnibox, true),
        S::Reload => reload(false),
        S::HardReload => reload(true),
        S::Back if target.can_back => command(Command::NavBack(active)),
        S::Forward if target.can_forward => command(Command::NavForward(active)),
        S::Back | S::Forward => Vec::new(),
        // F6 moves on to the toolbar, where the omnibox takes focus as when F6 cycles inside the
        // chrome; Shift+F6 goes back to the tab strip.
        S::NextRegion => focus(ChromeFocusRegion::Toolbar, true),
        S::PreviousRegion => focus(ChromeFocusRegion::TabStrip, false),
    }
}

impl<E: EngineHost, B: PrefsBackend> Core<E, B> {
    /// A reserved shortcut was pressed while the web view of `tab` had keyboard focus.
    pub(crate) fn on_shortcut(&mut self, tab: TabId, shortcut: Shortcut) {
        let Some(window) = self.tabs.get(&tab).map(|t| t.window) else {
            return;
        };
        let Ok(active) = self.active_tab(window) else {
            return;
        };
        let Some(info) = self.info(active) else {
            return;
        };
        let Some(w) = self.windows.get(&window) else {
            return;
        };
        let steps = steps(
            shortcut,
            &Target {
                window,
                tabs: &w.tabs,
                active,
                can_back: info.can_back,
                can_forward: info.can_forward,
            },
        );
        // The commands run with the authority of the window's chrome, which sends the same
        // commands for the same keys.
        let chrome = CallerContext {
            zone: Zone::Chrome,
            window_id: Some(window),
            tab_id: None,
            page: None,
            origin: "chrome".into(),
        };
        for step in steps {
            match step {
                Step::Command(c) => {
                    // A failed command changes nothing, as from the chrome (a tab that cannot
                    // be created shows a notice); the steps after it do not run.
                    if self.handle(&chrome, c).is_err() {
                        break;
                    }
                }
                Step::FocusChrome { region, select_all } => {
                    if let Ok(tab_id) = self.active_tab(window) {
                        self.emit(
                            window,
                            Event::FocusChrome(FocusChrome {
                                tab_id,
                                region,
                                select_all,
                            }),
                        );
                    }
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use vb_protocol::CommandEnvelope;
    use vb_protocol::validate::parse_command;
    use vb_security::Grantee;
    use vb_security::grants::is_granted;

    const ALL: [Shortcut; 22] = [
        Shortcut::NewTab,
        Shortcut::CloseTab,
        Shortcut::ReopenClosedTab,
        Shortcut::NextTab,
        Shortcut::PreviousTab,
        Shortcut::SelectTab(0),
        Shortcut::SelectTab(1),
        Shortcut::SelectTab(2),
        Shortcut::SelectTab(3),
        Shortcut::SelectTab(4),
        Shortcut::SelectTab(5),
        Shortcut::SelectTab(6),
        Shortcut::SelectTab(7),
        Shortcut::LastTab,
        Shortcut::NewWindow,
        Shortcut::FocusOmnibox,
        Shortcut::Reload,
        Shortcut::HardReload,
        Shortcut::Back,
        Shortcut::Forward,
        Shortcut::NextRegion,
        Shortcut::PreviousRegion,
    ];

    const W: WindowId = WindowId(3);
    const TABS: [TabId; 3] = [TabId(10), TabId(11), TabId(12)];

    fn target(active: TabId) -> Target<'static> {
        Target {
            window: W,
            tabs: &TABS,
            active,
            can_back: true,
            can_forward: true,
        }
    }

    fn activates(steps: &[Step]) -> Option<TabId> {
        match steps {
            [Step::Command(Command::TabActivate(r))] => {
                assert_eq!(r.window_id, W);
                Some(r.tab_id)
            }
            [] => None,
            other => panic!("unexpected steps {other:?}"),
        }
    }

    #[test]
    fn every_command_is_one_the_chrome_may_send_for_its_own_window() {
        for shortcut in ALL {
            for step in steps(shortcut, &target(TabId(11))) {
                if let Step::Command(c) = step {
                    let ty = c.command_type();
                    assert!(is_granted(Grantee::Chrome, ty), "{shortcut:?}: {ty:?}");
                    assert_eq!(
                        vb_security::grants::target_window(&c).unwrap_or(W),
                        W,
                        "{shortcut:?}"
                    );
                    // It passes the router's schema and range checks.
                    let text =
                        serde_json::to_string(&CommandEnvelope::new("s-1", c.clone())).unwrap();
                    assert_eq!(parse_command(&text).map(|(_, p)| p), Ok(c));
                }
            }
        }
    }

    #[test]
    fn tab_switching_wraps_and_selects_by_index() {
        let s = |shortcut, active| activates(&steps(shortcut, &target(active)));
        assert_eq!(s(Shortcut::NextTab, TabId(11)), Some(TabId(12)));
        assert_eq!(s(Shortcut::NextTab, TabId(12)), Some(TabId(10)));
        assert_eq!(s(Shortcut::PreviousTab, TabId(10)), Some(TabId(12)));
        assert_eq!(s(Shortcut::PreviousTab, TabId(11)), Some(TabId(10)));
        assert_eq!(s(Shortcut::SelectTab(0), TabId(12)), Some(TabId(10)));
        assert_eq!(s(Shortcut::SelectTab(2), TabId(10)), Some(TabId(12)));
        assert_eq!(s(Shortcut::LastTab, TabId(10)), Some(TabId(12)));
        // No such tab, or already active: nothing.
        assert_eq!(s(Shortcut::SelectTab(7), TabId(10)), None);
        assert_eq!(s(Shortcut::SelectTab(0), TabId(10)), None);
        assert_eq!(s(Shortcut::LastTab, TabId(12)), None);
        let single = Target {
            tabs: &TABS[..1],
            ..target(TabId(10))
        };
        assert!(steps(Shortcut::NextTab, &single).is_empty());
        assert!(steps(Shortcut::PreviousTab, &single).is_empty());
    }

    #[test]
    fn tab_actions_apply_to_the_active_tab() {
        let active = TabRef {
            window_id: W,
            tab_id: TabId(11),
        };
        let t = target(TabId(11));
        assert_eq!(
            steps(Shortcut::CloseTab, &t),
            [Step::Command(Command::TabClose(active))]
        );
        assert_eq!(
            steps(Shortcut::HardReload, &t),
            [Step::Command(Command::NavReload(NavReload {
                window_id: W,
                tab_id: TabId(11),
                bypass_cache: true,
            }))]
        );
        assert_eq!(
            steps(Shortcut::Back, &t),
            [Step::Command(Command::NavBack(active))]
        );
        let fresh = Target {
            can_back: false,
            can_forward: false,
            ..t
        };
        assert!(steps(Shortcut::Back, &fresh).is_empty());
        assert!(steps(Shortcut::Forward, &fresh).is_empty());
    }

    #[test]
    fn focus_shortcuts_hand_focus_to_the_chrome() {
        let t = target(TabId(10));
        let focus = |region, select_all| vec![Step::FocusChrome { region, select_all }];
        assert_eq!(
            steps(Shortcut::FocusOmnibox, &t),
            focus(ChromeFocusRegion::Omnibox, true)
        );
        assert_eq!(
            steps(Shortcut::NextRegion, &t),
            focus(ChromeFocusRegion::Toolbar, true)
        );
        assert_eq!(
            steps(Shortcut::PreviousRegion, &t),
            focus(ChromeFocusRegion::TabStrip, false)
        );
        // A new tab, then its omnibox, as when Ctrl+T is pressed in the chrome.
        assert!(matches!(
            steps(Shortcut::NewTab, &t).as_slice(),
            [
                Step::Command(Command::TabCreate(TabCreate {
                    window_id: W,
                    after_tab_id: None,
                    url: None
                })),
                Step::FocusChrome {
                    region: ChromeFocusRegion::Omnibox,
                    select_all: true
                }
            ]
        ));
    }
}
