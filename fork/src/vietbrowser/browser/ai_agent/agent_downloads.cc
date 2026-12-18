// Downloads from agent tabs during a session (add-ai-agent, design D8). See
// agent_downloads.h.

#include "vietbrowser/browser/ai_agent/agent_downloads.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/strcat.h"
#include "chrome/browser/profiles/profile.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/download_item_utils.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "vietbrowser/browser/ai_agent/agent_dialogs.h"
#include "vietbrowser/browser/ai_agent/agent_policy.h"
#include "vietbrowser/browser/ai_agent/agent_session.h"

namespace vietbrowser::ai_agent {

namespace {

// The address the question names: the download's own, or its tab's for
// blob: and data: downloads made by the page.
GURL QuestionUrl(download::DownloadItem& item,
                 content::WebContents& contents) {
  return KindOfAddress(item.GetURL()) == AddressKind::kWeb
             ? item.GetURL()
             : contents.GetLastCommittedURL();
}

}  // namespace

AgentDownloads::AgentDownloads(Profile& profile)
    : manager_(profile.GetDownloadManager()) {
  if (manager_) {
    observation_.Observe(manager_);
  }
}

AgentDownloads::~AgentDownloads() = default;

void AgentDownloads::OnDownloadCreated(content::DownloadManager* manager,
                                       download::DownloadItem* item) {
  // Downloads of earlier runs, loaded from history, are not new.
  if (item->GetState() != download::DownloadItem::IN_PROGRESS) {
    return;
  }
  content::WebContents* const contents =
      content::DownloadItemUtils::GetWebContents(item);
  AgentSession* const session = AgentSession::ForTab(contents);
  if (!session || session->user_has_control()) {
    return;
  }
  item->Pause();
  session->Ask(Question::Kind::kDownload, QuestionUrl(*item, *contents),
               *contents,
               base::BindOnce(&AgentDownloads::OnAnswer,
                              weak_factory_.GetWeakPtr(), item->GetGuid()));
}

void AgentDownloads::ManagerGoingDown(content::DownloadManager* manager) {
  observation_.Reset();
  manager_ = nullptr;
}

void AgentDownloads::OnAnswer(std::string guid, bool allowed) {
  download::DownloadItem* const item =
      manager_ ? manager_->GetDownloadByGuid(guid) : nullptr;
  if (!item) {
    return;
  }
  content::WebContents* const contents =
      content::DownloadItemUtils::GetWebContents(item);
  AgentSession* const session = AgentSession::ForTab(contents);
  if (allowed) {
    if (item->IsPaused()) {
      item->Resume(/*user_resume=*/true);
    }
    if (session) {
      session->AddNote(contents, "The user allowed the download.");
    }
    return;
  }
  if (item->GetState() == download::DownloadItem::COMPLETE) {
    item->DeleteFile(base::DoNothing());
    item->Remove();
  } else {
    // Cancelling removes the partial file.
    item->Cancel(/*user_cancel=*/true);
  }
  if (session) {
    session->AddNote(contents,
                     "The user refused the download: nothing was saved.");
  }
}

}  // namespace vietbrowser::ai_agent
