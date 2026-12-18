// Downloads from agent tabs during a session (add-ai-agent, design D8;
// spec "Confirmation before consequences"): a new download whose tab is an
// agent tab is paused and the user is asked. Allow resumes it; a refusal
// cancels it and removes its file, and the agent is told.
//
// A small file can be complete before the user answers: a pause stops the
// network, not data already received. A refusal then deletes the finished
// file and removes the download from the list.

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AGENT_DOWNLOADS_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AGENT_DOWNLOADS_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "content/public/browser/download_manager.h"

class Profile;

namespace vietbrowser::ai_agent {

class AgentDownloads : public content::DownloadManager::Observer {
 public:
  explicit AgentDownloads(Profile& profile);
  AgentDownloads(const AgentDownloads&) = delete;
  AgentDownloads& operator=(const AgentDownloads&) = delete;
  ~AgentDownloads() override;

  // content::DownloadManager::Observer:
  void OnDownloadCreated(content::DownloadManager* manager,
                         download::DownloadItem* item) override;
  void ManagerGoingDown(content::DownloadManager* manager) override;

 private:
  void OnAnswer(std::string guid, bool allowed);

  base::ScopedObservation<content::DownloadManager,
                          content::DownloadManager::Observer>
      observation_{this};
  raw_ptr<content::DownloadManager> manager_ = nullptr;
  base::WeakPtrFactory<AgentDownloads> weak_factory_{this};
};

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AGENT_DOWNLOADS_H_
