"""VietBrowser's model gateway, development version (add-ai-page-summary).

The gateway stands between the browser and an AI provider. It holds the
provider's key, so the key is never in the browser (spec model-gateway).

  vbai.config   settings and the private key file (design D3)
  vbai.server   the HTTP endpoints, limits and logging policy (D4, D11)
  vbai.summary  the summary types and the provider errors
  vbai.fake     the fake model used in test mode
  vbai.claude   the Claude provider (D5)
"""
