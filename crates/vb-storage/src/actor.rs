//! The IO actor (design D6): one thread that owns the SQLite connections and serves typed
//! requests from a channel, answering each on its own one-shot reply channel.

use crate::error::{Result, StorageError};
use crate::history::{self, HistoryDb, HistoryHandle, HistoryRequest};
use crate::migrate;
use crate::open::{ResetInfo, open_store};
use crate::prefs::{self, PrefsDb, PrefsHandle, PrefsRequest};
use std::path::{Path, PathBuf};
use std::sync::mpsc::{self, Receiver, Sender};
use std::sync::{Arc, Mutex, PoisonError};
use std::thread::{self, JoinHandle};

/// The one-shot channel a request is answered on.
pub(crate) type Reply<T> = Sender<Result<T>>;

/// A request to the IO actor.
#[derive(Debug)]
pub(crate) enum Request {
    History(HistoryRequest),
    Prefs(PrefsRequest),
    /// Answered once every earlier request has been applied.
    Flush(Reply<()>),
    /// Close the databases and stop the thread.
    Shutdown(Reply<()>),
}

/// The sending side shared by every handle.
#[derive(Debug, Clone)]
pub(crate) struct Client {
    tx: Sender<Request>,
    thread: Arc<Mutex<Option<JoinHandle<()>>>>,
}

impl Client {
    /// Sends the request built by `make` and waits for its answer.
    pub(crate) fn call<T>(&self, make: impl FnOnce(Reply<T>) -> Request) -> Result<T> {
        let (reply, answer) = mpsc::channel();
        self.tx
            .send(make(reply))
            .map_err(|_| StorageError::Closed)?;
        answer.recv().map_err(|_| StorageError::Closed)?
    }

    /// Sends the request built by `make` without waiting; the answer is read from the returned
    /// [`Pending`]. If the actor is gone, the request (and its reply channel) is dropped, so the
    /// answer reads as [`StorageError::Closed`].
    pub(crate) fn send<T>(&self, make: impl FnOnce(Reply<T>) -> Request) -> Pending<T> {
        let (reply, answer) = mpsc::channel();
        // A failed send drops the request with its reply sender; `answer` then reports Closed.
        let _ = self.tx.send(make(reply));
        Pending { answer }
    }

    pub(crate) fn flush(&self) -> Result<()> {
        self.call(Request::Flush)
    }

    /// Stops the actor and joins its thread. Calling it again is a no-op.
    pub(crate) fn shutdown(&self) -> Result<()> {
        let closed = match self.call(Request::Shutdown) {
            Err(StorageError::Closed) => Ok(()),
            other => other,
        };
        let thread = self
            .thread
            .lock()
            .unwrap_or_else(PoisonError::into_inner)
            .take();
        if let Some(thread) = thread {
            thread.join().map_err(|_| StorageError::Closed)?;
        }
        closed
    }
}

/// The answer to a request sent without waiting (design D6: the IO actor replies on a one-shot
/// channel). The browser thread polls it with [`Pending::try_take`] so that it never blocks on
/// storage; tests may [`Pending::wait`].
#[derive(Debug)]
pub struct Pending<T> {
    answer: Receiver<Result<T>>,
}

impl<T> Pending<T> {
    /// The answer, if it has arrived; `None` while the request is still being served. Returns
    /// the answer once: a later call reports [`StorageError::Closed`].
    pub fn try_take(&mut self) -> Option<Result<T>> {
        match self.answer.try_recv() {
            Ok(r) => Some(r),
            Err(mpsc::TryRecvError::Empty) => None,
            Err(mpsc::TryRecvError::Disconnected) => Some(Err(StorageError::Closed)),
        }
    }

    /// Blocks until the answer arrives.
    pub fn wait(self) -> Result<T> {
        self.answer.recv().map_err(|_| StorageError::Closed)?
    }
}

/// Locations of a profile's databases.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct StoragePaths {
    /// The history database.
    pub history: PathBuf,
    /// The preferences database.
    pub prefs: PathBuf,
}

impl StoragePaths {
    /// `history.sqlite` and `prefs.sqlite` in a profile directory (design D8 layout).
    pub fn in_profile_dir(dir: impl AsRef<Path>) -> Self {
        let dir = dir.as_ref();
        StoragePaths {
            history: dir.join("history.sqlite"),
            prefs: dir.join("prefs.sqlite"),
        }
    }
}

/// What happened while opening: databases that were unusable and were replaced by empty ones.
/// The core notifies the user of each (`NoticeKind::HistoryReset`, `NoticeKind::SettingsReset`).
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct OpenReport {
    /// Set when the history database was reset.
    pub history_reset: Option<ResetInfo>,
    /// Set when the preferences database was reset.
    pub prefs_reset: Option<ResetInfo>,
}

/// The running IO actor with its handles. Call [`Storage::shutdown`] (or `shutdown` on any
/// handle) before exiting so that the databases are closed cleanly; if every handle is dropped
/// instead, the thread closes them and ends on its own.
#[derive(Debug)]
pub struct Storage {
    /// History access.
    pub history: HistoryHandle,
    /// Preferences access.
    pub prefs: PrefsHandle,
    /// Databases reset while opening.
    pub report: OpenReport,
}

impl Storage {
    /// Starts the IO actor thread, which opens (creating, migrating or, when unusable, resetting)
    /// both databases, and returns once they are ready. Fails when a database cannot be opened
    /// for a reason other than its content (see [`crate::ResetReason`]).
    pub fn open(paths: &StoragePaths) -> Result<Storage> {
        let (tx, rx) = mpsc::channel();
        let (ready_tx, ready_rx) = mpsc::channel();
        let paths = paths.clone();
        let thread =
            thread::Builder::new()
                .name("vb-io".into())
                .spawn(move || match open_all(&paths) {
                    Ok((history, prefs, report)) => {
                        if ready_tx.send(Ok(report)).is_ok() {
                            run(history, prefs, &rx);
                        }
                    }
                    Err(e) => drop(ready_tx.send(Err(e))),
                })?;
        let opened = ready_rx.recv().unwrap_or(Err(StorageError::Closed));
        let report = match opened {
            Ok(report) => report,
            Err(e) => {
                // The thread has nothing left to do; a panic there is already reported as Closed.
                let _ = thread.join();
                return Err(e);
            }
        };
        let client = Client {
            tx,
            thread: Arc::new(Mutex::new(Some(thread))),
        };
        Ok(Storage {
            history: HistoryHandle::new(client.clone()),
            prefs: PrefsHandle::new(client),
            report,
        })
    }

    /// Stops the IO actor; see [`HistoryHandle::shutdown`].
    pub fn shutdown(&self) -> Result<()> {
        self.history.shutdown()
    }
}

fn open_all(paths: &StoragePaths) -> Result<(HistoryDb, PrefsDb, OpenReport)> {
    let (history, history_reset) = open_store(&paths.history, migrate::HISTORY)?;
    let (prefs, prefs_reset) = open_store(&paths.prefs, migrate::PREFS)?;
    Ok((
        HistoryDb::new(history),
        PrefsDb::new(prefs),
        OpenReport {
            history_reset,
            prefs_reset,
        },
    ))
}

/// The actor loop. Ends on a shutdown request or when every handle is gone.
fn run(mut history: HistoryDb, mut prefs: PrefsDb, rx: &Receiver<Request>) {
    while let Ok(request) = rx.recv() {
        match request {
            Request::History(r) => history::dispatch(&mut history, r),
            Request::Prefs(r) => prefs::dispatch(&mut prefs, r),
            Request::Flush(reply) => drop(reply.send(Ok(()))),
            Request::Shutdown(reply) => {
                let closed = history.close().and(prefs.close());
                drop(reply.send(closed));
                return;
            }
        }
    }
}
