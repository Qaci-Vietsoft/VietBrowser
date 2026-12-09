# Fork terms review: Google services, Chrome Web Store and patch licences

Date: 2026-12-09. Task 0.5 of the OpenSpec change `establish-chromium-fork`.

**This is desk research, not legal advice.** It records what public sources say on the date above, and says where a lawyer should look before VietBrowser relies on something.

**Labels**
- **[V]**: read in the cited source during this review.
- **[K]**: reported by secondary sources, not confirmed in a primary source.
- **[A]**: our own inference from the sources; no source states it.
- **Not found**: searched for and not found. Nothing was invented in its place.

**Sources and dates.** Every finding names its source and the date the source shows (publication, last update, or last commit), or says that no date is shown. All sources were accessed on 2026-12-09. Chromium source files were read on the `main` branch at commit `082c9de23fc9` (2026-12-09, version 161.0.8211.0). The pinned Extended Stable release (task 1.2) may differ in detail. A full source list is at the end.

## Summary

| # | Item | Finding in one line | Risk | Legal advice needed | Affected tasks |
|---|---|---|---|---|---|
| 1 | Component-update service | Google publishes no terms for third-party use of `update.googleapis.com`. Vivaldi has used it directly and Brave goes through its own proxy; Edge runs its own service. Chrome's CT log lists, which arrive in a component, may not be used for CT enforcement in other browsers without Google's written permission | Medium | Yes, before public release | 0.4(d) security-data source, 3.5 connection list, 3.6, D10 security-data check |
| 2 | Chrome Web Store installs | The store's terms describe its items as "for use in connection with Google Chrome". Brave, Vivaldi and Edge still support installs openly; Google's only reaction found was a 2020 banner aimed at Edge users, later removed [K] | Medium | Yes, before public release or marketing | D4 "kept" extension installs, 3.5 (extension update hosts) |
| 3 | Google sign-in in a fork | Signing in to Google websites is ordinary web use. Browser sign-in and Sync have been restricted to Google Chrome since 2021-03-15. Google may block sign-in from automated or embedded browsers | Low | No, for the current plan | 3.1, 3.3, 2.6 (tests must not sign in to real Google accounts) |
| 4 | Chromium API keys | Keys are bound to the legal entity that obtained them, and many APIs are "not intended for use in derived products". The Safe Browsing API is non-commercial only | Low (release builds have no keys) | No for the current plan; yes before adding any Google key | 3.1, D10 no-keys check, 0.4(e) phishing provider |
| 5 | Licences of reusable patches | Chromium and ungoogled-chromium's own patches are BSD. Some patches in ungoogled-chromium come from Bromite and are GPL-3.0. brave-core is MPL-2.0, a file-level copyleft | Low if the reuse rules in section 5 are followed | Only before reusing Bromite or brave-core code | D2 patch rules, 2.1, release notices (8.2) |
| 6 | Trademarks | "Chrome" and "Chromium" are Google trademarks, and Google's brand rules forbid using them in product names. The Chrome logo is not open-source licensed | Low if the string audit holds | Yes, for marketing text and the "VietBrowser" trademark search | 2.2, 2.3, 2.4, D5 |

**Recommendation for 0.4(d):** option (a), Chromium's default component-update service, for internal M1-F builds, limited to the security components (section 1). Get legal advice before the first public release. Option (b), republishing, costs more to run and leaves the legal question as open as before (section 1, Implications).

## 1. Chromium's component-update service

### Findings

- [V] The default endpoint is `https://update.googleapis.com/service/update2/json`, with `http://update.googleapis.com/service/update2/json` as a fallback. The code comment says the default "can be overridden with --component-updater=url-source=someurl", and `configurator_impl.cc` also accepts a URL override from configuration. Source: [component_updater_url_constants.cc](https://chromium.googlesource.com/chromium/src/+/main/components/component_updater/component_updater_url_constants.cc) and [configurator_impl.cc](https://chromium.googlesource.com/chromium/src/+/main/components/component_updater/configurator_impl.cc), `main` at 2026-12-09; accessed 2026-12-09.
- [V] The component updater "communicates with a set of servers using the Omaha protocol". It "begins checking for updates six minutes" after start-up. Source: [Component Updater README](https://chromium.googlesource.com/chromium/src/+/main/components/component_updater/README.md), `main` at 2026-12-09; accessed 2026-12-09.
- [V] An Omaha v3 request carries the operating system's version and architecture, each app's ID and version, random `requestid` and `sessionid` GUIDs and, only for opted-in users, a `userid`. Source: [Omaha Client-Server Protocol V3](https://github.com/google/omaha/blob/main/doc/ServerProtocolV3.md), last commit 2022-06-15; accessed 2026-12-09. [A] Chromium's JSON form of the protocol is assumed to carry similar fields; the traffic test (task 3.5) should confirm what is actually sent.
- [V] Chrome's `RegisterComponentsForUpdate()` registers, among others: CRLSet; PKI metadata (CT log lists, key-pin lists, Chrome Root Store data); SSL error assistant; file type policies (only with Safe Browsing); origin trials; subresource filter; optimization hints; on-device head suggest; safety tips; crowd deny; Widevine CDM; TranslateKit; hyphenation; and the recovery component (Windows and macOS). Source: [registration.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/component_updater/registration.cc), `main` at 2026-12-09; accessed 2026-12-09.
- [V] The CRLSet installer only accepts a component signed by a fixed key: `kCrlSetPublicKeySHA256` "is the SHA256 hash of the SubjectPublicKeyInfo of the key that's used to sign generated CRL sets." Source: [crl_set_component_installer.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/component_updater/crl_set_component_installer.cc), `main` at 2026-12-09; accessed 2026-12-09.
- [V] Chrome's CT log list policy: "Chrome's CT log lists may not be used to facilitate CT enforcement in TLS clients other than Chrome without explicit written permission from Chrome's CT team." It also warns of "unannounced changes to the log list to disrupt unauthorized use." Source: [Chrome's CT Log Lists](https://googlechrome.github.io/CertificateTransparency/log_lists.html), page source last changed 2025-10-03 (repository history); accessed 2026-12-09.
- [V] In Chromium, Certificate Transparency is enabled "by default for Chrome-branded builds" and "on an opt-in basis for other builds and embedders, controlled with the kCertificateTransparencyAskBeforeEnabling flag". The PKI metadata installer handles "CT log lists" and "key pins lists". Source: [system_network_context_manager.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/net/system_network_context_manager.cc) and [pki_metadata_component_installer.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/component_updater/pki_metadata_component_installer.cc), `main` at 2026-12-09; accessed 2026-12-09.
- **Not found:** published terms, policies or statements from Google on third-party Chromium browsers using `update.googleapis.com`, or on redistributing components. Searched: chromium.org, Chromium source documentation, Google developer sites, and general web search, on 2026-12-09.
- **Not found:** a licence for the data in the CRLSet and PKI metadata components. The installer source files carry the Chromium BSD header, which covers the code, not the data delivered. Source: file headers of the installers above; accessed 2026-12-09.
- [V] The Google Terms of Service cover "services" broadly ("apps and sites", "platforms", "integrated services", "devices"). Their abuse examples include "providing services that appear to originate from you (or someone else) when they actually originate from us". Source: [Google Terms of Service](https://policies.google.com/terms), effective 2026-07-30; accessed 2026-12-09. [A] Whether these terms bind a browser vendor whose product calls the update service, and whether republishing components (option b) falls under that example, are legal questions.

### What other Chromium browsers do

| Browser | Security components | Source |
|---|---|---|
| Brave | Proxies them through Brave's servers. "Requests for CRLSets are proxied" and "Requests for component updates are proxied", and "Google does not receive any information about which client is performing these requests (not even your IP address)". The Widevine CDM is the exception: "Brave is required to go through Google servers ... due to restrictions enforced by its ToS" | [V] [Brave wiki: Deviations from Chromium](https://github.com/brave/brave-browser/wiki/Deviations-from-Chromium-%28features-we-disable-or-remove%29), edited 2026-11-25; accessed 2026-12-09 |
| Brave (detail) | "Since, CRLSets is maintained by Google we will be proxying requests for CRLSets through crlsets[n].brave.com, crxdownload.brave.com (resources) and componentupdater.brave.com (component updates)" | [V] [brave-core PR #1581](https://github.com/brave/brave-core/pull/1581), merged 2019-03-18; accessed 2026-12-09 |
| Vivaldi | Fetches directly from Google: "The initial request for these downloads goes to the servers update.googleapis.com and clients2.google.com". It names "Certificate Assistant and the CRLset components" as the most important. This post is from 2019 and may be out of date | [V] [Vivaldi blog: Decoding network activity in Vivaldi](https://vivaldi.com/blog/decoding-network-activity-in-vivaldi/), published 2019-11-07; accessed 2026-12-09 |
| Microsoft Edge | Runs its own service. Microsoft lists endpoints that "Provide metadata for browser features such as tracking protection, certificate revocation lists, and other browser component updates" (`edge.microsoft.com` and Microsoft download hosts) | [V] [Allow list for Microsoft Edge endpoints](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-security-endpoints), dated 2026-11-19; accessed 2026-12-09 |
| ungoogled-chromium | Blocks them. Its README promises to "Block internal requests to Google at runtime" by domain substitution. The substitution pattern `google([A-Za-z\-]*?\\*?)\.com` matches `update.googleapis.com`. [A] So component updates, including CRLSets, are not fetched | [V] [README](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/README.md), last commit 2026-05-19; [domain_regex.list](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/domain_regex.list), last commit 2025-03-03; accessed 2026-12-09 |
| Opera | Not found | No primary or secondary source found on 2026-12-09 |

### Implications for VietBrowser

- **Option (a), the default service.**
  - It is what Vivaldi has used directly, and what Brave uses through a proxy. No published Google terms either allow or forbid it.
  - Release builds should register only the components the browser needs: CRLSet and PKI metadata at least, and probably the SSL error assistant. Components for features D4 turns off (optimization hints, on-device head suggest, safety tips, crowd deny, real-time URL allowlist, TranslateKit and others) should not be registered. [A]
  - The connection list (task 3.5) then names `update.googleapis.com` (HTTPS and the HTTP fallback), the download hosts, and the data sent. Brave's proxy list names the download hosts as `*.gvt1.com/edgedl/release2/chrome_component/*` and `dl.google.com/release2/chrome_component/*crl-set*`.
- **CT enforcement.** VietBrowser should not turn on CT enforcement with Chrome's CT log lists unless Chrome's CT team gives written permission. Chromium's default for builds that are not Chrome-branded is off, so doing nothing complies. This is an owner decision: CT enforcement protects users against mis-issued certificates.
- **Option (b), our own server republishing components.**
  - The data would still be Google's.
  - Republished files would either keep Google's signature, which is redistribution with no published permission, or be re-signed by us. Re-signing means patching the key hash, and we become responsible for the data.
  - Either way it costs more to run, and it raises the Terms of Service question ("appear to originate from you") rather than settling it.
  - A Brave-style proxy, which forwards requests and keeps Google's signatures, is a different option. It improves privacy, but it still depends on Google's service.
- **Widevine** (task 0.4(f)): per Brave, the CDM component has to come from Google's servers under its own terms. That belongs to the Widevine licence application, not to the security-data source.

### Legal advice needed: yes, before public release

- No terms are published, so whether a commercial browser may use the service at scale is unknown.
- Whether the Google Terms of Service bind a browser vendor's automated use is a legal question.
- The CT log list restriction shows that Google does attach conditions to some of this data.
- Internal M1-F builds can use option (a) in the meantime. [A]

## 2. Installing from the Chrome Web Store in a Chromium-based browser

### Findings

- [V] The Chrome Web Store Terms of Service, which users accept by using the store:
  - 1.2: "You may use the Web Store to browse, locate, and download Products (defined as software, content and digital materials created for use in connection with Google Chrome and distributed via the Web Store) for use in connection with Google Chrome."
  - 3.3: "You agree not to access (or attempt to access) the Web Store by any means other than through the interface that is provided by Google, unless you have been specifically allowed to do so in a separate agreement with Google," and "not ... through any automated means".
  - 8.4, for Google-developed products: Google "retains the right to remotely disable or remove those Products from your system".

  Source: [Google Chrome Web Store Terms of Service](https://ssl.gstatic.com/chrome/webstore/intl/en-US/gallery_tos.html) (the "Terms of Service" link in the store's footer), updated 2025-01-27; accessed 2026-12-09.
- [V] The Chrome Web Store Developer Agreement:
  - It defines the Web Store as the site "where Developers can publish Products for direct distribution to users of Google Chrome".
  - 5.2: the developer grants the user a licence to use Products "in connection with Google Chrome", unless the developer includes a separate end-user licence agreement.

  Source: [Google Chrome Web Store Developer Agreement](https://developer.chrome.com/docs/webstore/program-policies/terms), updated 2021-05-04; accessed 2026-12-09.
- [V] The Chrome additional terms "apply to the executable code version of Chrome and ChromeOS", not to other Chromium builds. Source: [Chrome/ChromeOS Additional Terms of Service](https://www.google.com/intl/en/chrome/terms/), last modified 2025-09-30; accessed 2026-12-09.
- [V] Chromium's built-in store and update URLs:
  - store: `https://chromewebstore.google.com/`;
  - extension update checks: `https://clients2.google.com/service/update2/crx`;
  - store API, used for item snippets and block status: `https://chromewebstore.googleapis.com/`.

  Source: [extension_urls.cc](https://chromium.googlesource.com/chromium/src/+/main/extensions/common/extension_urls.cc), `main` at 2026-12-09; accessed 2026-12-09.
- **Not found:** any Google statement that permits or forbids installs from the Chrome Web Store in Chromium-based browsers other than Chrome. Searched: the store's terms, the developer agreement, Chrome Web Store help, and general web search, on 2026-12-09.
- [K] In 2020 the store showed Edge users a banner saying Google "recommends" using Chrome to use extensions "securely". The banner did not block installs, and "Google has quietly removed this banner". Source: [9to5Google, "[Update: Removed] Google warns against installing Chrome extensions on Microsoft Edge"](https://9to5google.com/2020/03/09/google-chrome-microsoft-edge-extensions-warning/), 2020-03-09; accessed 2026-12-09.

### What other Chromium browsers do

| Browser | Chrome Web Store | Source |
|---|---|---|
| Brave | Installs directly: "Click Add to Brave on the top right of the page." Extension traffic is not proxied: "Brave does not proxy extensions hosted on Chrome Web Store, since the user chooses to install these", and "clients*.google.com and update.googleapis.com are needed to check for extension updates if you installed extensions" | [V] [Brave: Can I use extensions in Brave?](https://brave.com/learn/using-chrome-extensions-in-brave/), published 2025-06-02; [Brave wiki](https://github.com/brave/brave-browser/wiki/Deviations-from-Chromium-%28features-we-disable-or-remove%29), edited 2026-11-25; accessed 2026-12-09 |
| Vivaldi | Installs directly: "Click Add to Vivaldi". The store connection can be switched off under "Settings > Privacy and Security > Google Extensions" ("Web Store") | [V] [Vivaldi Help: Extensions](https://help.vivaldi.com/article/extensions/), no date shown; accessed 2026-12-09 |
| Microsoft Edge | Allowed behind the setting "Allow extensions from other stores". With the matching policy turned on, "users don't have to turn on the flag manually while installing extensions from other supported stores such as Chrome Web Store" | [V] [Edge policy ControlDefaultStateOfAllowExtensionFromOtherStoresSettingEnabled](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-browser-policies/controldefaultstateofallowextensionfromotherstoressettingenabled), updated 2026-11-03; accessed 2026-12-09 |
| ungoogled-chromium | Store integration is removed by its `disable-webstore-urls.patch`. The FAQ says: "Yes, but not via the Chrome Webstore interface", and points to a third-party extension for installs and updates | [V] [ungoogled-chromium FAQ](https://github.com/ungoogled-software/ungoogled-chromium-wiki/blob/master/faq.md), last commit 2026-07-25; [patch series](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/patches/series), last commit 2026-11-18; accessed 2026-12-09 |
| Opera | Not found. Web search surfaced only Opera forum threads; the one post checked did not answer the question, and no Opera help page was found | Search on 2026-12-09 |

### Implications for VietBrowser

- **What the terms bind.** The store terms and the developer licence describe store items as being for use with Google Chrome. They bind users and developers, not the browser vendor directly [A]. No clause names other browsers or forbids them. Every major Chromium-based browser supports store installs openly.
- **Keep it user-initiated.** D4's position stands: a store install is an ordinary visit to Google's website, followed by Chromium's install flow.
- **Connection list.** Background update checks (`clients2.google.com/service/update2/crx`, plus the download hosts) belong on the connection list, marked as present only after the user installs a store extension. No proxy is needed; Brave does not proxy this traffic either.
- **Marketing.** Phrases such as "works with the Chrome Web Store" use Google's marks (section 6). Get legal review of the wording before using them.
- **Extension compatibility.** Extensions that call `chrome.identity.getAuthToken` will fail (section 3).
- **Optional:** a setting that turns the store connection off, as Vivaldi has.

### Legal advice needed: yes, before public release or marketing

The literal wording ("for use in connection with Google Chrome") points one way, and industry practice points the other. Internal builds are not affected. [A]

## 3. Google sign-in in a fork

### Findings

- [V] Google's 2021 announcement:
  - "We are limiting access to our private Chrome APIs starting on March 15, 2021."
  - Users' "data will continue to be available in their Google Account".
  - The guidance for vendors links to the chromium.org API Keys page.

  Source: [Chromium Blog, "Limiting Private API availability in Chromium"](https://blog.chromium.org/2021/01/limiting-private-api-availability-in.html), 2021-01-15; accessed 2026-12-09.
- [K] The page Google linked "lists 20 APIs, including those for calling on services like Google Translate and Safe Browsing." Source: [Computerworld](https://www.computerworld.com/article/3603917/google-to-cut-off-other-chromium-based-browsers-from-access-to-services-such-as-sync.html), 2021-01-19; accessed 2026-12-09. **Not found:** Google's own full list of the restricted APIs.
- [V] The chromium.org API Keys page says:
  - "signing in to Chromium is restricted (as the OAuth 2.0 token cannot be generated)."
  - Since M69, with a client ID set, "signing in with your Google Account to any Google web property will also attempt to sign you in to Chromium". To avoid this, "remove your OAuth 2.0 client ID and client secret from your build".
  - "The default Chromium chrome.identity.getAuthToken API ... will fail outside of Google Chrome as the implementation uses restricted APIs."

  Source: [Chromium API Keys](https://www.chromium.org/developers/how-tos/api-keys/), no date shown (history requires sign-in); accessed 2026-12-09.
- [V] Google Account Help:
  - "Google might stop sign-ins from browsers that: Don't support JavaScript or have JavaScript turned off; Have unsecure or unsupported extensions added; Are being controlled through software automation rather than a human; Are embedded in a different application".
  - "These and other browsers support JavaScript: Chrome, Safari, Firefox, Opera, Edge".

  Source: [Sign in with a supported browser](https://support.google.com/accounts/answer/7675428?hl=en), no date shown; accessed 2026-12-09.
- [V] Google has been "blocking sign-ins from embedded browser frameworks" such as CEF since June 2019. Source: [Google Security Blog, "Better protection against Man in the Middle phishing attacks"](https://security.googleblog.com/2019/04/better-protection-against-man-in-middle.html), 2019-04-18; accessed 2026-12-09.
- [V] For OAuth: "All embedded webviews will be blocked starting on September 30, 2021". This applies to apps that embed webviews. Source: [Google Developers Blog, "Upcoming security changes to Google's OAuth 2.0 authorization endpoint in embedded webviews"](https://developers.googleblog.com/upcoming-security-changes-to-googles-oauth-20-authorization-endpoint-in-embedded-webviews/), 2021-06-29; accessed 2026-12-09.
- [V] "Sign In With Google" for websites:
  - Its library is "designed to be compatible with most common browsers and platforms. It is not guaranteed to work on all browsers or platforms."
  - It "is only supported on the latest two versions of each browser".
  - The compatibility table lists Chrome, Edge, Firefox and Safari.

  Source: [Google Identity: Supported browsers and platforms](https://developers.google.com/identity/gsi/web/guides/supported-browsers), last updated 2026-09-01; accessed 2026-12-09.
- [V] Microsoft lists `accounts.google.com` and `oauth2.googleapis.com` as "required to ensure profile sign-in with Google" in Edge. Source: [Allow list for Microsoft Edge endpoints](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-security-endpoints), dated 2026-11-19; accessed 2026-12-09. [A] This is Microsoft's own integration; its terms are not public.
- [V] Brave changed "gaia URL to be no-thanks.invalid", so browser-level Google account requests go nowhere. Source: [brave-core PR #512](https://github.com/brave/brave-core/pull/512), merged 2018-09-27; accessed 2026-12-09. ungoogled-chromium carries `disable-gaia.patch`. Source: [patch series](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/patches/series), last commit 2026-11-18; accessed 2026-12-09.

### Implications for VietBrowser

- **Design and spec.** D4 and the spec scenario "Signing in to Google on a website" match the sources: with no OAuth client ID, Chromium does not try to sign the browser in when a user signs in on a Google site. A full browser is not an "embedded webview" or an "embedded browser framework" in the sense of these policies. [A]
- **Tests.** Automated tests must not sign in to real Google accounts, because Google may block browsers "controlled through software automation". Task 3.3 already uses a local server; the smoke test (2.6) should do the same.
- **Version support.** "Sign In With Google" is supported only on "the latest two versions of each browser". Tracking Extended Stable (D3) leaves VietBrowser several Chrome majors behind Stable, and that may cause sign-in friction on some sites. [A] Watch for it in testing; it is not a terms issue.
- **Extensions.** Some extensions (those using `getAuthToken`) will not work. The API Keys page points embedders to a prototype replacement.

### Legal advice needed: no, for the current plan

VietBrowser calls no private API, and signing in on a website is the user's own use of Google. Legal advice is needed only if browser-level Google account features are wanted later.

## 4. Chromium's API-key terms

### Findings

- [V] The chromium.org API Keys page says:
  - "Software distribution with keys acquired for yourself is allowed, but the keys themselves cannot be shared with parties outside the legal entity that accepted the API ToS."
  - "the keys you have now acquired are not for distribution purposes and must not be shared with other users."
  - "Many of the Google APIs used by Chrome are specific to Google and not intended for use in derived products."
  - For some APIs extra quota can be bought, and "For APIs that do not have a 'Pricing' link, additional quota is not available for purchase."

  Source: [Chromium API Keys](https://www.chromium.org/developers/how-tos/api-keys/), no date shown; the same text is in [docs/api_keys.md](https://chromium.googlesource.com/chromium/src/+/HEAD/docs/api_keys.md), `HEAD` at 2026-12-09; accessed 2026-12-09.
- [V] The Google APIs Terms of Service say:
  - "Developer credentials (such as passwords, keys, and client IDs) are intended to be used by you and identify your API Client. You will keep your credentials confidential ... Developer credentials may not be embedded in open source projects."
  - Developers may not "Sublicense an API for use by a third party."

  Source: [Google APIs Terms of Service](https://developers.google.com/terms), last modified 2021-11-09; accessed 2026-12-09.
- [V] "The Safe Browsing API is for non-commercial use only. If you need to use APIs to detect malicious URLs for commercial purposes – meaning 'for sale or revenue-generating purposes' – please refer to the Web Risk API." Source: [Safe Browsing APIs (v4)](https://developers.google.com/safe-browsing/v4), last updated 2026-03-10, and [Safe Browsing overview](https://developers.google.com/safe-browsing), no date shown; accessed 2026-12-09.
- [V] Chromium's own comparison says that in Google Chrome "Google API keys are added by Google", while for Chromium "Google API keys depend on the distribution". Source: [chromium_browser_vs_google_chrome.md](https://chromium.googlesource.com/chromium/src/+/main/docs/chromium_browser_vs_google_chrome.md), `main` at 2026-12-09; accessed 2026-12-09.
- [V] Other browsers:
  - ungoogled-chromium builds with `google_api_key=""`, `google_default_client_id=""`, `use_official_google_api_keys=false` and `safe_browsing_mode=0`. Source: [flags.gn](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/flags.gn), repository state 2026-12-01; accessed 2026-12-09.
  - Brave proxies Safe Browsing and geolocation requests through its own servers. Source: [Brave wiki](https://github.com/brave/brave-browser/wiki/Deviations-from-Chromium-%28features-we-disable-or-remove%29), edited 2026-11-25; accessed 2026-12-09.

### Implications for VietBrowser

- **D4 is sound.** The no-keys rule in D4 is stricter than the API Keys page requires.
- **Wording of F-3.** Design F-3 ("keys are not for redistribution") slightly simplifies the sources:
  - Shipping software with your own keys is allowed, but the keys must stay inside the legal entity that obtained them.
  - Many Chrome APIs are closed to derived products in any case.
  - The APIs Terms add confidentiality, and forbid embedding keys in open-source projects.

  The owner may want to adjust F-3. This review does not edit it.
- **Before adding a Google API.** For example a paid Web Risk key: use VietBrowser's own key under that API's terms, keep it out of any public repository, and list the service on the connection list.
- **Phishing protection (0.4(e)).** F-5 is confirmed: the Safe Browsing API cannot be used for a commercial product, so the choice is Web Risk, an agreement with Google, or another feed.
- **Geolocation.** Brave proxies geolocation requests, which suggests Chromium's network geolocation depends on a Google API. [A] Without keys, it may not work on some platforms; see the open questions.

### Legal advice needed: no for the current plan; yes before adding any Google API key

Release builds ship without keys, so no API Terms apply to them. Legal advice is needed before adding a key and when choosing between Safe Browsing and Web Risk terms (0.4(e)).

## 5. Licences of patches considered for reuse

### Findings

- [V] Chromium's licence is BSD-style ("Copyright 2015 The Chromium Authors"). Binary redistribution "must reproduce the above copyright notice", and "Neither the name of Google LLC nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission." Source: [Chromium LICENSE](https://chromium.googlesource.com/chromium/src/+/main/LICENSE), `main` at 2026-12-09; accessed 2026-12-09.
- [V] Third-party code in Chromium keeps its own licences. `about:credits` is generated from per-directory metadata by `tools/licenses/licenses.py`, which has a separate template for reciprocal licences (`about_credits_reciprocal.tmpl`). Source: [licenses.py](https://chromium.googlesource.com/chromium/src/+/main/tools/licenses/licenses.py), `main` at 2026-12-09; accessed 2026-12-09.
- [V] ungoogled-chromium:
  - Its licence is "BSD 3-Clause License, Copyright (c) 2015-2026, The ungoogled-chromium Authors"; its README says "BSD-3-clause". Source: [LICENSE](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/LICENSE), last commit 2026-01-28; [README](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/README.md), last commit 2026-05-19; accessed 2026-12-09.
  - It "selectively borrows many features" from the Inox patchset, Bromite, Debian and Iridium. Its `patches/core/` and `patches/extra/` folders keep subfolders per origin: `ungoogled-chromium`, `inox-patchset`, `bromite`, `debian`, `iridium-browser`. Source: [patches directory](https://github.com/ungoogled-software/ungoogled-chromium/tree/master/patches), repository state 2026-12-01; accessed 2026-12-09.
- [V] Licences of those origins:

  | Origin | Licence | Patches in ungoogled-chromium | Source |
  |---|---|---|---|
  | ungoogled-chromium | BSD-3-Clause | most | as above |
  | Inox patchset | BSD-2-Clause (GitHub licence metadata). The repository is archived; last push 2019-03-20 | 5 in `core/`, 5 in `extra/` | [gcarq/inox-patchset](https://github.com/gcarq/inox-patchset); accessed 2026-12-09 |
  | Bromite | **GPL-3.0**: "The patches published as part of the Bromite project are released under GNU GPL v3." Its successor Cromite is also GPL-3.0 (GitHub metadata) | 1 in `core/` (`disable-fetching-field-trials.patch`), 3 in `extra/` | [Bromite README](https://github.com/bromite/bromite/blob/master/README.md), last commit 2022-12-09; [uazo/cromite](https://github.com/uazo/cromite); accessed 2026-12-09 |
  | Debian | Debian's copyright file: `debian/*` is "BSD-3-clause", and `debian/patches/ungoogled/*` is "BSD-3-clause" | in `extra/debian` | [Debian chromium copyright](https://metadata.ftp-master.debian.org/changelogs//main/c/chromium/unstable_copyright), unstable, no date shown; accessed 2026-12-09 |
  | Iridium | GitHub reports BSD-3-Clause for the repository, a Chromium tree. **Not found:** a separate licence statement for Iridium's patches | 2 in `core/`, 5 in `extra/` | [iridium-browser/iridium-browser](https://github.com/iridium-browser/iridium-browser); accessed 2026-12-09 |

- [V] brave-core is licensed under the Mozilla Public License 2.0, per its LICENSE file and GitHub metadata. Its `patches/*.patch` files are plain diffs with no licence header; for example, `chrome-browser-component_updater-registration.cc.patch` adds `RegisterBraveComponentsForUpdate()` to a Chromium file. Its `chromium_src/` override files carry MPL-2.0 headers. Source: [brave-core LICENSE](https://github.com/brave/brave-core/blob/master/LICENSE), last commit 2019-11-04; [brave-core patches](https://github.com/brave/brave-core/tree/master/patches), repository state 2026-12-09; accessed 2026-12-09.
- [V] Under MPL-2.0:
  - "Modifications" include "(a) any file in Source Code Form that results from an addition to, deletion from, or modification of the contents of Covered Software; or (b) any new file in Source Code Form that contains any Covered Software" (section 1.10).
  - Anyone distributing an executable must make the MPL-covered source available and "inform recipients ... how they can obtain a copy" (section 3.2).
  - The FAQ adds: "new files containing no MPL-licensed code are not Modifications" (Q11). On combining MPL and BSD code "in the same executable program", it answers "Yes" (Q13).

  Source: [MPL 2.0 text](https://www.mozilla.org/en-US/MPL/2.0/), no date shown; [MPL 2.0 FAQ](https://www.mozilla.org/en-US/MPL/2.0/FAQ/), last updated 2024-01-30; accessed 2026-12-09.

### Implications for VietBrowser

- **ungoogled-chromium's own patches, and the Inox and Debian ones,** are permissive and can be reused in our BSD overlay [A]. Conditions:
  - keep the copyright notice and licence;
  - name the origin and licence in the patch header (D2 already requires a header; task 2.1 can add "origin" and "licence" fields);
  - add the notice to the credits shipped with binaries.
- **Bromite-origin patches** (in ungoogled-chromium's `bromite/` folders) are GPL-3.0. Do not reuse them. GPL-3.0 code in the build may impose copyleft terms on the whole binary; that is a legal question. [A]
- **brave-core:** use it as a reference for what to turn off, not as code to copy. If copying is ever wanted:
  - put the copied code in its own files under `fork/src/vietbrowser/`, keeping the MPL header;
  - publish those files' source with every binary release;
  - do not let our patches put MPL-covered lines into Chromium's files, because that creates files under two licences. [A]
- **Credits.** Binary releases must ship Chromium's credits (`about:credits`) plus VietBrowser's additions (BSD clause 2). The verify step for release notices fits with task 8.2.

### Legal advice needed: only before reusing Bromite or brave-core code

Reusing BSD patches with their notices kept needs no legal advice. Copying any Bromite (GPL-3.0) or brave-core (MPL-2.0) code does: GPL scope and mixed-licence files are legal questions.

## 6. Trademarks: "Chrome" and "Chromium"

### Findings

- [V] Google's trademark list includes "Chrome™ browser", "Chromium™ open source project", "Google Chrome™ browser" and "Google Chrome Extensions™ plug-ins". Source: [Google Brand Resource Center: Trademark list](https://about.google/brand-resource-center/trademark-list/), no date shown; accessed 2026-12-09.
- [V] Google's brand guidance:
  - "Don't use, incorporate, or combine any of our trademarks (names or logos) into your brand name, product name, business name, trade name, website domain, or slogan."
  - "Don't imply endorsement."
  - Allowed without asking: "refer to Google or our products in an informational context in plain text".

  Source: [Google Brand Resource Center: Guidance](https://about.google/brand-resource-center/guidance/), no date shown; accessed 2026-12-09.
- [V] Chromium's documentation: "the Google Chrome logo and related assets is a trademark which we don't want to release under Chromium's open source license." By default, Chromium builds "with the open source chromium assets and branding". Source: [google_chrome_branded_builds.md](https://chromium.googlesource.com/chromium/src/+/main/docs/google_chrome_branded_builds.md), `main` at 2026-12-09; accessed 2026-12-09.
- [V] The Google Terms of Service say: "Don't remove, obscure, or alter any of our branding, logos, or legal notices." Source: [Google Terms of Service](https://policies.google.com/terms), effective 2026-07-30; accessed 2026-12-09.
- **Not found:** a Google statement on other browsers using the `Chrome/<version>` token in the User-Agent string, which all Chromium-based browsers send. Searched: the brand pages above, on 2026-12-09.

### Implications for VietBrowser

- **Names.** "VietBrowser" is fine. "Chrome" and "Chromium" must not appear in the product name, installer, bundle or app identifiers, domain or slogan. This is already covered by the string audit (2.4) and branding (2.2).
- **Describing the product.** Plain-text phrases such as "built on the open-source Chromium project" fit the "informational context in plain text" allowance [A]. Do not use Chrome or Chromium logos.
- **Strings that remain.** Chromium UI strings that refer to Google's own site ("Chrome Web Store") are plain-text references. List them as allowed exceptions in `fork/string-audit.json`.
- **Client hints.** The brand list (2.3) must not claim "Google Chrome". [A]
- **User-Agent.** The `Chrome/<version>` token (D5) is an industry-wide compatibility token. No source addresses it.

### Legal advice needed: yes, for marketing text and the product name

Legal advice is needed for marketing text that mentions Google products, and for a trademark search and registration of "VietBrowser" in Vietnam and the target markets. Neither was researched here. The risk is low as long as the string audit holds.

## Open questions for the owner

1. **0.4(d):** accept option (a) for internal M1-F builds now, with legal advice before public release? Should we also ask Google (the Chrome team) for written confirmation?
2. **CT enforcement:** leave it off, which is Chromium's default for builds that are not Chrome-branded, or ask Chrome's CT team for permission to enforce with their log lists?
3. **Proxy:** should component and extension traffic go through our own proxy, as Brave does, for user privacy? This costs servers and operating work, and does not change the terms question.
4. **Chrome Web Store wording:** how should the product and its marketing describe store support? Have the wording reviewed.
5. **0.4(e):** Safe Browsing is non-commercial only. Get pricing and terms for Web Risk, or for another feed.
6. **Geolocation:** is network-based location without a Google key acceptable, or is a provider needed? This needs a test on Windows and macOS.
7. **Repository visibility:** will the `fork/` repository be public? This affects MPL and GPL obligations, and the APIs Terms ban on credentials in open-source projects.
8. **Patch reuse policy:** confirm "no Bromite (GPL-3.0) patches, and no brave-core code copied without legal review".
9. **Trademark:** commission a trademark search and registration for "VietBrowser".
10. **0.4(f):** the Widevine CDM component comes from Google's servers under its own terms (per Brave). Include this in the Widevine application.
11. **Design F-3:** adjust its wording to match section 4?

## Source check

- Every finding in sections 1 to 6 names a linked source, the date the source shows (or "no date shown"), and the access date 2026-12-09.
- Findings with no primary source are labelled [K]: the 2020 Chrome Web Store banner, and the count of 20 restricted APIs.
- Searched for and not found:
  - published Google terms for third-party use of the component-update service;
  - a licence for the CRLSet and PKI metadata data;
  - a Google statement on other Chromium browsers installing from the Chrome Web Store;
  - Google's own list of the APIs restricted in 2021;
  - Opera's official handling of components and store installs;
  - a separate licence statement for Iridium's patches;
  - a Google statement on the `Chrome/<version>` User-Agent token.
- Some sites could not be read: the history pages for the chromium.org and Chromium API-key documents need sign-in, so their last-change dates are unknown. Brave's help centre (support.brave.app) returned HTTP 403, so Brave's own learn page was used instead. Debian's salsa server and the Arch Linux mailing list blocked automated access; another copy of Debian's copyright file was used, and the Arch post was not needed. Opera's add-ons page for "Install Chrome Extensions" returned HTTP 404.

## Sources

All accessed 2026-12-09.

| Source | Date shown |
|---|---|
| [Chromium API Keys](https://www.chromium.org/developers/how-tos/api-keys/) | none |
| [Chromium docs/api_keys.md](https://chromium.googlesource.com/chromium/src/+/HEAD/docs/api_keys.md) | `HEAD` 2026-12-09 |
| [Chromium Blog: Limiting Private API availability in Chromium](https://blog.chromium.org/2021/01/limiting-private-api-availability-in.html) | 2021-01-15 |
| [Computerworld: Google to cut off other Chromium-based browsers from access to services such as Sync](https://www.computerworld.com/article/3603917/google-to-cut-off-other-chromium-based-browsers-from-access-to-services-such-as-sync.html) | 2021-01-19 |
| [Component Updater README](https://chromium.googlesource.com/chromium/src/+/main/components/component_updater/README.md) | `main` 2026-12-09 |
| [component_updater_url_constants.cc](https://chromium.googlesource.com/chromium/src/+/main/components/component_updater/component_updater_url_constants.cc) | `main` 2026-12-09 |
| [configurator_impl.cc](https://chromium.googlesource.com/chromium/src/+/main/components/component_updater/configurator_impl.cc) | `main` 2026-12-09 |
| [registration.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/component_updater/registration.cc) | `main` 2026-12-09 |
| [crl_set_component_installer.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/component_updater/crl_set_component_installer.cc) | `main` 2026-12-09 |
| [pki_metadata_component_installer.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/component_updater/pki_metadata_component_installer.cc) | `main` 2026-12-09 |
| [system_network_context_manager.cc](https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/net/system_network_context_manager.cc) | `main` 2026-12-09 |
| [extension_urls.cc](https://chromium.googlesource.com/chromium/src/+/main/extensions/common/extension_urls.cc) | `main` 2026-12-09 |
| [chromium_browser_vs_google_chrome.md](https://chromium.googlesource.com/chromium/src/+/main/docs/chromium_browser_vs_google_chrome.md) | `main` 2026-12-09 |
| [google_chrome_branded_builds.md](https://chromium.googlesource.com/chromium/src/+/main/docs/google_chrome_branded_builds.md) | `main` 2026-12-09 |
| [Chromium LICENSE](https://chromium.googlesource.com/chromium/src/+/main/LICENSE) | `main` 2026-12-09 |
| [tools/licenses/licenses.py](https://chromium.googlesource.com/chromium/src/+/main/tools/licenses/licenses.py) | `main` 2026-12-09 |
| [Omaha Client-Server Protocol V3](https://github.com/google/omaha/blob/main/doc/ServerProtocolV3.md) | last commit 2022-06-15 |
| [Chrome's CT Log Lists](https://googlechrome.github.io/CertificateTransparency/log_lists.html) | last commit 2025-10-03 |
| [Google Terms of Service](https://policies.google.com/terms) | effective 2026-07-30 |
| [Google APIs Terms of Service](https://developers.google.com/terms) | last modified 2021-11-09 |
| [Safe Browsing overview](https://developers.google.com/safe-browsing) | none |
| [Safe Browsing APIs (v4)](https://developers.google.com/safe-browsing/v4) | last updated 2026-03-10 |
| [Chrome Web Store Terms of Service](https://ssl.gstatic.com/chrome/webstore/intl/en-US/gallery_tos.html) | updated 2025-01-27 |
| [Chrome Web Store Developer Agreement](https://developer.chrome.com/docs/webstore/program-policies/terms) | updated 2021-05-04 |
| [Chrome/ChromeOS Additional Terms of Service](https://www.google.com/intl/en/chrome/terms/) | last modified 2025-09-30 |
| [9to5Google: Google warns against installing Chrome extensions on Microsoft Edge (updated: removed)](https://9to5google.com/2020/03/09/google-chrome-microsoft-edge-extensions-warning/) | 2020-03-09 |
| [Google Account Help: Sign in with a supported browser](https://support.google.com/accounts/answer/7675428?hl=en) | none |
| [Google Security Blog: Better protection against Man in the Middle phishing attacks](https://security.googleblog.com/2019/04/better-protection-against-man-in-middle.html) | 2019-04-18 |
| [Google Developers Blog: OAuth 2.0 changes for embedded webviews](https://developers.googleblog.com/upcoming-security-changes-to-googles-oauth-20-authorization-endpoint-in-embedded-webviews/) | 2021-06-29 |
| [Google Identity: Supported browsers and platforms](https://developers.google.com/identity/gsi/web/guides/supported-browsers) | last updated 2026-09-01 |
| [Brave wiki: Deviations from Chromium](https://github.com/brave/brave-browser/wiki/Deviations-from-Chromium-%28features-we-disable-or-remove%29) | edited 2026-11-25 |
| [brave-core PR #1581](https://github.com/brave/brave-core/pull/1581) | merged 2019-03-18 |
| [brave-core PR #512](https://github.com/brave/brave-core/pull/512) | merged 2018-09-27 |
| [Brave: Can I use extensions in Brave?](https://brave.com/learn/using-chrome-extensions-in-brave/) | 2025-06-02 |
| [brave-core LICENSE](https://github.com/brave/brave-core/blob/master/LICENSE) | last commit 2019-11-04 |
| [brave-core patches](https://github.com/brave/brave-core/tree/master/patches) | repository state 2026-12-09 |
| [Vivaldi blog: Decoding network activity in Vivaldi](https://vivaldi.com/blog/decoding-network-activity-in-vivaldi/) | 2019-11-07 |
| [Vivaldi Help: Extensions](https://help.vivaldi.com/article/extensions/) | none |
| [Microsoft Learn: Allow list for Microsoft Edge endpoints](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-security-endpoints) | 2026-11-19 |
| [Microsoft Learn: Edge policy ControlDefaultStateOfAllowExtensionFromOtherStoresSettingEnabled](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-browser-policies/controldefaultstateofallowextensionfromotherstoressettingenabled) | updated 2026-11-03 |
| [ungoogled-chromium README](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/README.md) | last commit 2026-05-19 |
| [ungoogled-chromium LICENSE](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/LICENSE) | last commit 2026-01-28 |
| [ungoogled-chromium domain_regex.list](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/domain_regex.list) | last commit 2025-03-03 |
| [ungoogled-chromium patch series](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/patches/series) | last commit 2026-11-18 |
| [ungoogled-chromium patches directory](https://github.com/ungoogled-software/ungoogled-chromium/tree/master/patches) | repository state 2026-12-01 |
| [ungoogled-chromium flags.gn](https://github.com/ungoogled-software/ungoogled-chromium/blob/master/flags.gn) | repository state 2026-12-01 |
| [ungoogled-chromium FAQ](https://github.com/ungoogled-software/ungoogled-chromium-wiki/blob/master/faq.md) | last commit 2026-07-25 |
| [gcarq/inox-patchset](https://github.com/gcarq/inox-patchset) | last push 2019-03-20 (archived) |
| [Bromite README](https://github.com/bromite/bromite/blob/master/README.md) | last commit 2022-12-09 |
| [uazo/cromite](https://github.com/uazo/cromite) | GitHub licence metadata |
| [iridium-browser/iridium-browser](https://github.com/iridium-browser/iridium-browser) | GitHub licence metadata |
| [Debian chromium copyright (unstable)](https://metadata.ftp-master.debian.org/changelogs//main/c/chromium/unstable_copyright) | none |
| [MPL 2.0 text](https://www.mozilla.org/en-US/MPL/2.0/) | none |
| [MPL 2.0 FAQ](https://www.mozilla.org/en-US/MPL/2.0/FAQ/) | last updated 2024-01-30 |
| [Google Brand Resource Center: Trademark list](https://about.google/brand-resource-center/trademark-list/) | none |
| [Google Brand Resource Center: Guidance](https://about.google/brand-resource-center/guidance/) | none |
