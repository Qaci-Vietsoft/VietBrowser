# Security providers: desk research for scam and login protection

Date: 2026-12-10. Input to task 0.2 and the owner decisions of the OpenSpec change `add-scam-and-login-protection` (design D2, D4, D7, D8).

This page collects facts. It does not choose a provider. Section 5 is a summary for the owner's legal review, not legal advice.

**Labels**
- **[V]**: read in the cited primary source (the provider's own page or terms, or the law text in Vietnam's Official Gazette).
- **[S]**: secondary source only (news, law-firm or consultancy summary). Treated as **unconfirmed**.
- **[O]**: our own observation on 2026-12-10, for example a measured API response.
- **[A]**: our inference. No source states it.
- **Not found**: searched for and not found. Nothing was invented in its place.

**Method.** Web pages and public legal texts only. Nothing was signed up for, bought or requested from any provider. No feed data was downloaded, except a few single responses from the public Pwned Passwords range API (four prefixes, 11 requests in total, some with padding), to check response sizes. All sources were accessed on 2026-12-10. Each claim below names its source and the date the source shows, or says that no date is shown.

## Summary

| Item | Finding in one line |
|---|---|
| Web Risk price | `threatLists.computeDiff` is free. `hashes.search` costs USD 50.00 per 1,000 calls with no free tier. Above 100,000 calls a month, Google says "Contact sales" |
| Web Risk terms | The docs say "The information returned by the Web Risk must not be redistributed". The Cloud terms let a customer build Web Risk into its own application. Whether our server may serve Web Risk-derived lists to browser installs is **still open**; only Google can confirm it in writing |
| Web Risk warnings | Google-derived warnings must say "Advisory provided by Google" and link to set "learn more" sites. Warnings from other sources must not carry that attribution. That affects the merged-list design in D2 |
| Safe Browsing API | Non-commercial only, "unless you have a separate agreement with Google". Confirmed |
| Cheapest global feeds | PhishTank (free, commercial use allowed, but new sign-ups are closed) and CERT Polska (free for any purpose, but aimed at Poland). OpenPhish's free feed is non-commercial only. URLhaus is malware-only and may need a paid licence for commercial use |
| Pwned Passwords API | Free, no key, no rate limit, no attribution required. HIBP's terms allow commercial use and use for third parties. A clause against building "a substantially similar service" still applies |
| Pwned Passwords data | Official downloader (a .NET tool). About 2.2 billion SHA-1 hashes and about 80 to 100 GB of text, by our estimate from a sample. No versioned releases; data is added continuously |
| Vietnamese sources | No public API, feed or reuse terms found for the National Cybersecurity Center's list (tinnhiemmang.vn, 125,608 entries) or for ChongLuaDao. Both point businesses to a contact address. The khonggianmang.vn sites did not resolve on 2026-12-10 |
| Vietnamese law | The texts named in D8 have changed. The Cybersecurity Law 2018 ceased on 2026-07-01 (new Law 116/2025/QH15). Decree 53/2022 is replaced in substance by Decree 333/2026. Decree 13/2023 ceased on 2026-01-01 (Decree 356/2025). The new law and decree require some services to keep system logs with IP addresses for at least 12 months. That may conflict with a no-logging policy |
| Cốc Cốc on Linux | Yes, as "Experimental" .deb and .rpm builds on the official download page |

## 1. Google Web Risk

### 1.1 What the APIs do

- [V] **Lookup API** (`uris.search`): the client sends the full URL. "URLs aren't hashed, so the server knows which URLs you look up." Source: [Overview of Web Risk](https://docs.cloud.google.com/web-risk/docs/overview), last updated 2026-12-03; accessed 2026-12-10.
- [V] **Update API**: the client downloads hash prefixes with `threatLists.computeDiff` and checks URLs locally. Only on a local prefix match does it call `hashes.search` with the prefix, and Google returns the matching full SHA-256 hashes. Source: [Using the Update API](https://docs.cloud.google.com/web-risk/docs/update-api), last updated 2026-12-03; accessed 2026-12-10.
- [V] "In the majority of cases the hash prefixes are 4 bytes long". The `hashPrefix` sent "must contain the exact hash prefix that is present in the local database". Source: same page.
- [V] List entries are SHA-256 hashes "between 4 and 32 bytes". "The URLs themselves are not stored in the Web Risk lists." Source: [Web Risk Lists](https://docs.cloud.google.com/web-risk/docs/lists), last updated 2026-12-03; accessed 2026-12-10.
- [V] Threat types: `MALWARE`, `SOCIAL_ENGINEERING`, `UNWANTED_SOFTWARE` and `SOCIAL_ENGINEERING_EXTENDED_COVERAGE`. There is no billing list type. Source: [ThreatType reference](https://docs.cloud.google.com/web-risk/docs/reference/rest/v1/ThreatType), last updated 2026-05-11; accessed 2026-12-10.
- [V] The Extended Coverage list gives "improved coverage of phishing and deceptive sites by up to 90% in some cases", with "a small amount (<10%) of potential false positives". Source: [Using the Extended Coverage list](https://docs.cloud.google.com/web-risk/docs/extended-coverage), last updated 2026-12-03; accessed 2026-12-10.
- [V] Clients "are required to maintain a local cache". Each full hash has a positive cache time (`expireTime`), and each prefix has a negative cache time (`negativeExpireTime`). Positive cache times are "typically short (a few minutes)". Source: [Caching](https://docs.cloud.google.com/web-risk/docs/caching), last updated 2026-12-03; accessed 2026-12-10.
- [V] Clients must obey `minimumWaitDuration`. The first request must come "at a random interval between 0 and 1 minutes after the client starts". Source: [Request Frequency](https://docs.cloud.google.com/web-risk/docs/request-frequency), last updated 2026-12-03; accessed 2026-12-10.
- [V] Setting up requires a Google Cloud project with billing enabled. Source: [Detect malicious URLs with Web Risk](https://docs.cloud.google.com/web-risk/docs/quickstart), no date shown; accessed 2026-12-10.

### 1.2 Price and free tier

All prices in USD. Google says that customers paying in another currency pay "the prices listed in your currency on Cloud Platform SKUs".

| Call | Free usage | Price | Source |
|---|---|---|---|
| Lookup API `uris.search` | 100,000 calls per month | USD 0.50 per 1,000 calls above that | [V] [Web Risk pricing](https://cloud.google.com/web-risk/pricing), no date shown; accessed 2026-12-10 |
| Update API `threatLists.computeDiff` | "unlimited free use" | Free | same |
| Update API `hashes.search` | **None** | **USD 50.00 per 1,000 calls** | same |
| `uris.search` when `computeDiff` is also used | None | Charged as `hashes.search` | same: "Calling threatLists.computeDiff changes the pricing of uris.search calls to the pricing of hashes.search calls." |
| Submission API | | "Contact sales" | [V] [Web Risk product page](https://cloud.google.com/security/products/web-risk), no date shown; accessed 2026-12-10 |

- [V] Google's own examples: 2,000 `hashes.search` calls in a month cost USD 100; 50,000 cost USD 2,500. Source: [Web Risk pricing](https://cloud.google.com/web-risk/pricing), no date shown; accessed 2026-12-10.
- **Sources disagree above 100,000 calls a month.** The pricing page shows a flat USD 50.00 per 1,000 `hashes.search` calls with no upper tier. The product page shows USD 50 per 1,000 for "1 to 100,000 calls/month" and "Contact sales" for 100,001 and more. For `uris.search` the product page shows "Contact sales" above 10,000,000 calls a month. Sources: [Web Risk pricing](https://cloud.google.com/web-risk/pricing) and [Web Risk product page](https://cloud.google.com/security/products/web-risk), no dates shown; accessed 2026-12-10.
- [V] New Google Cloud customers "get $300 in free credits". Source: [Detect malicious URLs with Web Risk](https://docs.cloud.google.com/web-risk/docs/quickstart), no date shown; accessed 2026-12-10. [A] Whether the credits apply to Web Risk calls was not checked.

### 1.3 Terms that decide whether our server may serve our clients

**Against serving Web Risk data to our browser installs:**
- [V] "Note: The information returned by the Web Risk must not be redistributed." Source: [Overview of Web Risk](https://docs.cloud.google.com/web-risk/docs/overview), last updated 2026-12-03; accessed 2026-12-10.
- [V] Customer "will not, and will not allow End Users to ... (c) sell, resell, sublicense, transfer, or distribute any or all of the Services". Source: [Google Cloud Terms of Service](https://cloud.google.com/terms), section 3.3, last modified 2026-12-04; accessed 2026-12-10.

**For it:**
- [V] Customer "may use the Services, and integrate the GCP Services ... into any Customer Application that has material value independent of the Services". Source: [Google Cloud Terms of Service](https://cloud.google.com/terms), section 1.1, last modified 2026-12-04; accessed 2026-12-10.
- [V] "Customer Application" means "a software program that Customer creates or hosts using the GCP Services". "End Users" means "the individuals who are permitted by Customer to use the Services". Source: same, definitions.
- [V] The Web Risk docs describe the Update API as letting "your client applications download and store hashed versions of the unsafe lists in a local database". Source: [Overview of Web Risk](https://docs.cloud.google.com/web-risk/docs/overview), last updated 2026-12-03; accessed 2026-12-10.
- [V] The product page lists "Proactively protect citizens from online threats" among common uses. Source: [Web Risk product page](https://cloud.google.com/security/products/web-risk), no date shown; accessed 2026-12-10.

**Conditions on showing warnings:**
- [V] Web Risk service terms: Customer may display a warning "provided that (i) the applicable Customer Application has received from Google an updated list (via the applicable API method) before the expiration time provided by the applicable API response or within 30 minutes if no expiration time is specified; and (ii) Customer provides attribution and conspicuous notice that the reliability and accuracy of the protection cannot be guaranteed". Source: [Google Cloud Service Specific Terms](https://cloud.google.com/terms/service-terms), section 48 "Web Risk", last modified 2026-12-07; accessed 2026-12-10.
- [V] From the User warnings guidelines (source: [User warnings](https://docs.cloud.google.com/web-risk/docs/user-warnings), last updated 2026-12-03; accessed 2026-12-10):
  - warnings must not say the page is unsafe "without a doubt"; they must use words "such as: suspected, potentially, possible, likely, may be";
  - the warning "must enable the user to learn more" at www.antiphishing.org (social engineering), Google Search Central (malware) or Google's Unwanted Software Policy (unwanted software);
  - "you must give attribution to Google by including the line 'Advisory provided by Google,' with a link to the Web Risk Advisory";
  - "If your product also shows warnings based on other sources, you must not include the Google attribution in warnings derived from non-Google data";
  - a warning may be shown only when a `hashes.search` response matched the full hash "and the cached response is still valid at the time a warning is shown". "Under no other circumstances may a warning be shown";
  - the notice that protection is not perfect "must be visible to them before they enable the protection", and must mention both false positives and false negatives.
- **Not found:** any Web Risk term on caching `hashes.search` results on a server shared by many end users, other than the client caching rules in 1.1. Searched the Web Risk docs, the Cloud terms and the service terms on 2026-12-10.

**Status: still open.** The sources point both ways. Google states a ban on redistribution, but also allows building Web Risk into a customer's own application for its end users. Only Google can say whether a browser vendor's server may pass prefixes and full hashes to its installs. [A] Ask Google Cloud sales for written confirmation of the exact architecture in D2, before any build depends on it.

### 1.4 Google's consumer Safe Browsing API

- [V] "These APIs are for non-commercial use only; commercial users should refer to the Web Risk API." Source: [Safe Browsing APIs (v4)](https://developers.google.com/safe-browsing/v4), last updated 2026-03-10; accessed 2026-12-10.
- [V] "Unless you have a separate agreement with Google, you may not use the Safe Browsing API for commercial purposes." The terms also forbid treating a URL as unsafe "unless your application has received from Google updated information ... within the past thirty minutes", and forbid Google attribution on warnings for sites not on Google's list. Source: [Safe Browsing Terms of Service](https://developers.google.com/safe-browsing/terms), last modified 2025-11-20; accessed 2026-12-10.
- **Confirmed:** non-commercial only. A separate agreement with Google is the stated exception. **Not found:** any public route or price for such an agreement.

### 1.5 What this means for D2 [A]

- **Cost scales with full-hash cache misses on our server, not with users.** The server can cache each prefix until `negativeExpireTime` and each full hash until `expireTime`, for all users at once. Monthly cost = cache misses x USD 0.05. The miss rate is unknown until a server runs. The example figures above (USD 100 for 2,000 calls, USD 2,500 for 50,000) give the scale.
- **The Lookup API is ruled out by D1.** It is cheaper per call, but sends full URLs to Google.
- **Merged lists conflict with the attribution rule.** If Vietnamese entries are merged into the same lists as Google's, the warning page cannot tell which warnings must say "Advisory provided by Google" and which must not. The list builder needs to keep the source of each entry, and the client needs a way to show attribution only for Google-derived matches (for example separate lists, or per-match metadata). This is a design change to check in the D2 task.
- **"Learn more" links.** D2 points "Learn more" to VietBrowser's help page. For Google-derived warnings, Web Risk requires a link to the sites listed in 1.3. Our help page could carry those links, but Google would have to accept that.
- **Settings text.** The user protection notice must be shown before the user turns protection on, not only on the warning page.
- **Billing list.** Web Risk has no billing list. If Chromium's v4 client checks one (the D2 [A] on `GetListsToCheck`), Web Risk cannot fill it.
- **30 minutes.** The spec allows 60 minutes between list updates. Web Risk requires a fresh list "within 30 minutes if no expiration time is specified". In D2, every warning follows a full-hash lookup whose response carries an expiry time, so the rule is probably met through that step. Google should confirm this together with 1.3.

## 2. Other global phishing and malware feeds

Only Web Risk (and the consumer Safe Browsing API) deliver hash prefixes. Every other feed below delivers URLs or domains, which our list builder would canonicalise, hash and serve in v4 format. [A] Hashing a feed and serving the prefixes to browsers is still use and distribution of the feed's data, so each feed's redistribution terms apply.

### 2.1 Comparison

| Feed | Content | Format | Update | Price (2026-12-10) | Commercial use and redistribution |
|---|---|---|---|---|---|
| PhishTank (Cisco Talos) | Verified phishing URLs | URL list (CSV, JSON, XML) | Hourly | Free | Commercial use "OK". Redistribution to end users not addressed. New sign-ups closed |
| OpenPhish Community | Phishing URLs | Text file of URLs | 12 hours | Free | Personal use only. No commercial use, no redistribution |
| OpenPhish Premium / Platinum | Phishing URLs with 15+ attributes | CSV, JSON, TXT | 5 minutes | Not published; annual flat fee; 14-day trial | By written agreement |
| abuse.ch URLhaus | Malware distribution URLs only, not phishing | CSV, JSON, hostfile, RPZ, plain text | Every 5 minutes | Free for not-for-profit; commercial use "may require a paid subscription" (price not published) | Commercial licence through Spamhaus |
| Spamhaus DBL | Low-reputation domains, including phishing | DNS query or RPZ zone | Real time | Free for low-volume non-commercial use; commercial price after a trial | Commercial subscription required |
| Netcraft | Phishing, fake shops and 100+ attack types | Not published | Deltas every 5 minutes | Not published ("Request a demo") | By agreement; Netcraft says it feeds browser anti-phishing programs |
| APWG eCrime eXchange | Phishing URLs and other event data | API | Continuous | USD 7,500 or 15,000 a year for tiers with the phish data module | Under APWG's data sharing agreement |
| CERT Polska Warning List | Phishing domains aimed at Polish users | hosts, RPZ, other | Fetch every 5 minutes advised | Free | Any purpose, including commercial; attribution not required |
| Phishing.Database (GitHub) | Phishing domains and URLs | Text lists | "Regularly" | Free | Repository is MIT; upstream sources not documented |
| Phishing Army | Phishing domains (aggregator) | Text, adblock, RPZ and others | Not stated | Free | Business users must check each upstream source's terms |
| PhishStats | Phishing URLs | REST API | Every 90 minutes | Free key: 150 requests a day; paid plans not priced here | Not found |
| Cloudflare | Per-URL phishing details; feeds inside Cloudflare Gateway | API | n/a | Depends on Cloudflare plan | No redistributable list found |
| Microsoft SmartScreen | n/a | n/a | n/a | n/a | No public API found |
| Yandex Safe Browsing API | URL threat types | API | n/a | Free with key | "may not use the Service for commercial projects" |

Sources for each row follow.

### 2.2 Details and sources

**PhishTank**
- [V] "PhishTank is free to everyone, both the website and the data (via the API)." To "Is it OK to use the API for both commercial and non-commercial uses?" the answer is "Yes, it is OK." Operated by Cisco Talos. Source: [PhishTank FAQ](https://phishtank.org/faq.php), no date shown; accessed 2026-12-10.
- [V] Downloadable databases are "updated hourly" in XML, CSV, serialized PHP and JSON. Automated fetching needs an application key; "Without this key, you will be limited to a few downloads per day." Source: [PhishTank Developer Information](https://phishtank.org/developer_info.php), no date shown; accessed 2026-12-10.
- [V] "New user registration temporarily disabled." Source: [PhishTank registration](https://phishtank.org/register.php), no date shown; accessed 2026-12-10. [A] Without an account there is no application key, so only a few downloads a day are possible.
- **Not found:** terms on passing PhishTank data to end users. The site's "Terms of Use" link goes to Cisco's general [End User License Agreement](https://www.cisco.com/c/en/us/about/legal/cloud-and-software/end_user_license_agreement.html), which was not reviewed. Unconfirmed.

**OpenPhish**
- [V] Community feed: updated every 12 hours, free, text file, "Limited" commercial use. Premium and Platinum: every 5 minutes, CSV and JSON, "Contact Us". "For more information and pricing details, please send us an email from a domain owned by your organization." Law enforcement "may be eligible to access the Premium Gov Feed at no cost." Source: [OpenPhish Phishing Feeds](https://openphish.com/phishing_feeds.html), no date shown; accessed 2026-12-10.
- [V] Community terms: "The Services are provided solely for your personal use." "You agree not to use any part of the Services for any commercial purposes, including, but not limited to, security operations, threat intelligence, detection, enrichment, product development, automation, customer protection, or other business functions ... without the prior written consent of OpenPhish." No licensing, distribution, display or "derivative works" without written permission. Source: [OpenPhish Terms of Use](https://openphish.com/terms.html), no date shown; accessed 2026-12-10.
- [V] The GitHub copy of the community feed says "Updated every 12 hours" and "Non-commercial use only". Source: [openphish/public_feed README](https://github.com/openphish/public_feed), last pushed 2026-12-10; accessed 2026-12-10.
- [V] Paid feed: "Refreshed every 5 minutes", "more than 15 attributes", JSON, CSV or TXT. Pricing is "an annual subscription basis with a flat fee structure". "Yes, we offer a 14-day free trial." Listed uses include "Provide protection to your customers" and "Test your proprietary software or detection engine". Source: [OpenPhish Knowledge Base](https://openphish.com/kb.html), no date shown; accessed 2026-12-10.
- [V] Volume snapshot: 5,582 new phishing URLs and 161 brands in the past 7 days. Source: [OpenPhish home page](https://openphish.com/), live figures; accessed 2026-12-10.

**abuse.ch URLhaus**
- [V] abuse.ch terms, effective 2025-11-04, last updated 2026-10-21:
  - the platforms are free "for not-for-profit purposes, subject to usage limitations";
  - "Use of the Platforms listed below by companies, networks, or individuals with commercial or for-profit needs may require a paid subscription, which will be managed by Spamhaus", listing URLhaus;
  - Spamhaus "acts as the primary licensee of the abuse.ch datasets";
  - users may not "copy, adapt, alter, translate, modify or make derivative works based on the Platforms" without consent, or "use any high volume automatic ... process to access, search or harvest information";
  - data may not be used for AI training without Spamhaus' consent;
  - Feodo Tracker, SSL Blacklist and YARAify are CC0 "for both commercial and non-commercial purposes". URLhaus is not in that group.

  Source: [abuse.ch Terms of Use](https://abuse.ch/terms-of-use/); accessed 2026-12-10.
- [V] An Auth-Key is required. Dumps "are generated every 5 minutes". Formats include CSV and JSON dumps, RPZ, a hostfile and a plain-text URL list. Commercial users "may require a paid subscription for the enhanced abuse.ch commercial API". URLhaus does not accept phishing: "Phishing is not Malware". Source: [URLhaus API](https://urlhaus.abuse.ch/api/), no date shown; accessed 2026-12-10.
- [V] URLhaus submissions are shared with Spamhaus DBL, SURBL and Google Safe Browsing. Source: [URLhaus About](https://urlhaus.abuse.ch/about/), no date shown; accessed 2026-12-10.
- **Not found:** a published price for commercial access.

**Spamhaus**
- [V] The DBL "includes domains which are used in unsolicited bulk email including phishing, fraud, malware distribution". Use "is free of charge for low-volume, non-commercial users". "Where data is being used for commercial purposes, an annual subscription-based service is required", with a free 30-day trial. Source: [Spamhaus Domain Blocklist](https://www.spamhaus.org/blocklists/domain-blocklist/), no date shown; accessed 2026-12-10.
- [V] Commercial use "will require a subscription to our Datafeed Service". Source: [Spamhaus DNS Blocklists Terms of Use](https://www.spamhaus.org/blocklists/dnsbl-fair-use-policy/), no date shown; accessed 2026-12-10.
- [V] "Pricing is based on users and query volume, with final costs provided after the trial." Source: [Spamhaus Data Query Service](https://www.spamhaus.com/product/data-query-service/), no date shown; accessed 2026-12-10.
- [A] Per-domain DNS queries from our server would be fine for privacy, since they come from the server. Per-domain queries from the browser would break D1. The RPZ zone gives the whole list for local use.

**Netcraft**
- [V] ".02% False Positive Rate and 3 to 5 million live block patterns across 100 attack types". "Publish delta every 5 minutes with new blocks and unblocks." Malicious URLs are sent to "Major web browser anti-phishing programs". Prices are not shown; the page offers "Request a demo". Source: [Netcraft Threat Feeds](https://www.netcraft.com/platform/threat-intelligence-feeds/), no date shown; accessed 2026-12-10.

**APWG eCrime eXchange (eCX)**
- [V] Annual dues: Premium USD 15,000, Sponsoring USD 7,500, Corporate USD 5,000, Individual Corporate USD 2,500, Accredited Reporter USD 1,500. "Access to eCX Phish Data Module" is listed for Premium and Sponsoring only. Applicants receive "a data sharing agreement and invoice". Discounts are sometimes offered to non-profits and government bodies. The page shows "$"; [A] USD assumed for a US organisation. Source: [APWG Membership](https://apwg.org/membership/), no date shown; accessed 2026-12-10.
- [V] eCX data is used by "browser developers and security vendors who use the data to block phishing". eCX is "Licensed, or agreement-based ... distinctly not public open feeds". Source: [APWG eCX](https://apwg.org/ecx/), no date shown; accessed 2026-12-10.
- **Not found:** the data sharing agreement's text, so redistribution terms are unconfirmed.

**CERT Polska Warning List**
- [V] "The Warning List may be used by any user for any purpose, including commercial purposes". "Attribution of the data source is not required." Attribution, if given, must not imply endorsement. Lists should be updated every 5 minutes. Domains stay listed for 6 months. The list covers sites that "trick Polish internet users". Source: [CERT Polska Warning List](https://cert.pl/en/warning-list/), no date shown; accessed 2026-12-10.

**Phishing.Database**
- [V] Licence: MIT (repository metadata). Last push 2026-12-09. The README reports 498,340 phishing domains and 785,929 phishing links in total, and "The files are updated regularly." Sources: [GitHub API for Phishing-Database/Phishing.Database](https://api.github.com/repos/Phishing-Database/Phishing.Database) and [README](https://github.com/Phishing-Database/Phishing.Database); accessed 2026-12-10.
- **Unconfirmed:** where its entries come from. The README and its source repository do not name upstream feeds. If entries come from feeds with non-commercial terms, the MIT licence on the repository does not clear them.

**Phishing Army**
- [V] Phishing Army is an aggregator. Its sources include PhishTank, OpenPhish, CERT Polska, Phishunt, urlscan.io, PhishStats and others. "Any company ... using Phishing Army is solely responsible for reviewing the terms of every upstream source". Sources: [Phishing Army Usage and licensing](https://phishing.army/license/) and [Sources](https://phishing.army/sources/), no dates shown; accessed 2026-12-10. [A] Since OpenPhish's community feed is a source, commercial use carries OpenPhish's restriction.

**PhishStats**
- [V] "Free key: 150 requests a day. Paid plans go up to 10,000." The database is "updated every 90 minutes". Source: [PhishStats](https://phishstats.info/), no date shown; accessed 2026-12-10.
- **Not found:** licence or redistribution terms. The plans page did not load.

**Cloudflare**
- [V] Cloudflare's threat intelligence APIs include "Phishing Intelligence", which "Provides phishing details about a URL". Call limits depend on the plan. Source: [Cloudflare Threat Intelligence APIs](https://developers.cloudflare.com/security-center/intel-apis/); accessed 2026-12-10.
- [V] Custom Indicator Feeds are for use in Cloudflare Gateway. Subscribers "must be authorized by a provider". Source: [Cloudflare Custom Indicator Feeds](https://developers.cloudflare.com/security-center/indicator-feeds/); accessed 2026-12-10.
- [A] A per-URL API sends the full URL, which D1 forbids if done per visit. **Not found:** a Cloudflare phishing list that a browser vendor may redistribute.

**Microsoft**
- **Not found:** a public API that gives third-party browsers SmartScreen URL reputation, or a downloadable Microsoft phishing list. Searched Microsoft Learn and the general web on 2026-12-10. Search results describe SmartScreen as built into Edge and Windows.

**Yandex Safe Browsing API**
- [V] "The User may not use the Service for commercial projects or others with limited access." "The Service may gather information about materials checked, including URL and visit frequency". Source: [Yandex Safe Browsing API terms](https://yandex.ru/legal/yandex_sb_api/?lang=en), no date shown; accessed 2026-12-10. Not viable.

## 3. Have I Been Pwned: Pwned Passwords

### 3.1 Range API

- [V] "The Pwned Passwords API is freely accessible without the need for a subscription and API key." Source: [HIBP API v3](https://haveibeenpwned.com/API/v3), no date shown; accessed 2026-12-10.
- [V] "There is no rate limit on the Pwned Passwords API." Source: same, "Rate limiting".
- [V] Call: `GET https://api.pwnedpasswords.com/range/{first 5 SHA-1 chars}`. There are 1,048,576 prefixes, and "every single one will return HTTP 200". The docs say a range "typically returns approximately 800 hash suffixes". Source: same.
- [V] NTLM hashes are available with `?mode=ntlm`. Source: same.
- [V] `Add-Padding: true` "Pads out responses to ensure all results contain a random number of records between 800 and 1,000." "Padded entries always have a password count of 0 and can be discarded once received." Source: same.
- [O] **The documented sizes are out of date.** Four ranges sampled on 2026-12-10 returned 1,924, 2,509, 1,943 and 2,046 suffixes (prefixes 21BD1, 00000, 8F3A2, FFFFF). With `Add-Padding: true`, 21BD1 returned 2,117 lines (193 with count 0) and 00000 returned 2,658 (149 with count 0). Padding still works, but responses are now well above 1,000 lines.
- [O] Responses carried `cache-control: public, max-age=2678400` (31 days) and a `cf-cache-status: HIT` header (Cloudflare).
- [V] User agent: Pwned Passwords endpoints "accept requests without this header, but identifying your application is recommended". Source: [HIBP API v3](https://haveibeenpwned.com/API/v3), no date shown; accessed 2026-12-10.
- [V] "There is no licencing or attribution requirements on the Pwned Passwords API, although it is welcomed if you would like to include it." Source: same, "License".
- [V] Scale: "over 18 billion requests monthly", "cache hit ratio over 99.9%", served through Cloudflare. Source: [Pwned Passwords](https://haveibeenpwned.com/Passwords), no date shown; accessed 2026-12-10.

### 3.2 Terms of use

- [V] "Pwned Passwords (including the range API and downloadable hash sets) ... may be used for any lawful purpose, including within commercial products and for the benefit of third parties. The third-party, resale and Permitted Purpose restrictions in these Terms don't apply to them; the restriction on building a substantially similar service continues to apply." Source: [HIBP Terms of Use](https://haveibeenpwned.com/TermsOfUse), last updated 2026-10-27; accessed 2026-12-10.
- [V] That restriction reads: users may not "build or operate a breach database, breach search engine or similar service that provides substantially the same functionality as the Services". "Attribution isn't required for Pwned Passwords". Source: same.
- [A] **Still open:** whether a VietBrowser `/range` endpoint that only our browser uses counts as "a similar service". Option (b) in D4 (hosting the data and answering range queries ourselves) is closer to that wording than option (a) (forwarding and caching). A short written question to HIBP would settle it.

### 3.3 Downloadable data

- [V] "All password hashes are also available for download as either SHA-1 or NTLM." Downloads use `hibp password download` (HIBP CLI) or "The standalone Pwned Passwords Downloader", which queries the API "for every single hash prefix". Source: [HIBP API v3](https://haveibeenpwned.com/API/v3), no date shown; accessed 2026-12-10.
- [V] The downloader is a .NET global tool (`dotnet tool install --global haveibeenpwned-downloader`). It needs the .NET 11 SDK; native packages exist for Linux x64 and Arm64. It writes one file (`--single`) or one file per range, supports NTLM (`--ntlm`), checks each range against `Content-MD5`, and re-downloads only changed ranges using saved ETags. Source: [PwnedPasswordsDownloader README](https://github.com/HaveIBeenPwned/PwnedPasswordsDownloader), last pushed 2026-11-12; accessed 2026-12-10. The downloader code is BSD-3-Clause (repository metadata, same page).
- [V] "That tool alone calls the API around a million times during download". Source: [Troy Hunt: Processing 630 Million More Pwned Passwords, Courtesy of the FBI](https://www.troyhunt.com/processing-630-million-more-pwned-passwords-courtesy-of-the-fbi/), 2025-12-13; accessed 2026-12-10.
- **Record count: no official current figure found.** Known additions:
  - [V] November 2025: "1.3 billion unique passwords, 625 million of which we'd never seen before". The addition increased "the size of each hash range by an average of about 50%". Source: [Troy Hunt: 2 Billion Email Addresses Were Exposed](https://www.troyhunt.com/2-billion-email-addresses-were-exposed-and-we-indexed-them-all-in-have-i-been-pwned/), 2025-11-05; accessed 2026-12-10.
  - [V] December 2025: 630 million passwords from the FBI, of which 46 million were new. Source: [Troy Hunt: Processing 630 Million More Pwned Passwords](https://www.troyhunt.com/processing-630-million-more-pwned-passwords-courtesy-of-the-fbi/), 2025-12-13; accessed 2026-12-10.
  - [O] Estimate from the four sampled ranges: about 2,105 suffixes per range x 1,048,576 ranges = **about 2.2 billion SHA-1 hashes**. Unconfirmed: four ranges are a small sample.
- **Size: no official current figure found.** [O] The sampled ranges averaged about 82,700 bytes, so per-range files total **about 87 GB**. A single file adds the 5-character prefix to each line, about 98 GB. Unconfirmed estimate. D4's "tens of gigabytes" understates it.
- **Refresh cadence.** [V] HIBP no longer publishes numbered versions. The FBI has been "sending over passwords ... for the last four years", and "If you're downloading it all offline, go and grab the latest data now". Source: [Troy Hunt, 2025-12-13](https://www.troyhunt.com/processing-630-million-more-pwned-passwords-courtesy-of-the-fbi/); accessed 2026-12-10. [A] A local copy goes stale continuously. A periodic incremental run of the downloader (ETag-based) keeps it current.
- **Licence of the data.** [V] Covered by the Terms of Use clause in 3.2 ("downloadable hash sets ... any lawful purpose, including within commercial products"). **Not found:** a separate open-data licence for the hash sets.

## 4. Vietnamese sources

### 4.1 Who runs the national centre now

- [S] Vietnam's National Cyberspace Security Monitoring Center (NCSC) and VNCERT/CC were merged into one centre called VNCERT, "trực thuộc Trung tâm An ninh mạng quốc gia của Cục A05, Bộ Công an" (under the National Cybersecurity Center of Department A05, Ministry of Public Security). Source: [Nhân Dân: Hợp lực bảo vệ an ninh mạng trong giai đoạn mới](https://nhandan.vn/post-871684.html), 2025-04-11; accessed 2026-12-10.
- [S] From 2025-03-01 the Ministry of Public Security took over network information security tasks from the former Ministry of Information and Communications. Source: [VnEconomy](https://vneconomy.vn/chuyen-nhiem-vu-bao-dam-an-toan-thong-tin-mang-tu-bo-thong-tin-va-truyen-thong-ve-bo-cong-an.htm), 2025-02-28; accessed 2026-12-10.
- [S] Department A05 was renamed "Cục An ninh mạng" (Department of Cybersecurity) from 15 September 2026, under Decree 10/2026/NĐ-CP and Decision 5796/QĐ-BCA. Source: [LSVN](https://lsvn.vn/doi-ten-cuc-an-ninh-mang-va-phong-chong-toi-pham-su-dung-cong-nghe-cao-a179209.html), 2026-09-16; accessed 2026-12-10.
- [V] tinnhiemmang.vn's footer names "Trung tâm An ninh mạng quốc gia, Cục An ninh mạng, Lô E2 Hoàng Quán Chi, Cầu Giấy, Hà Nội", phone (+84) 593505999, email contact@nca.gov.vn (decoded from the page's protected email link). Source: [Tín nhiệm mạng: Liên hệ](https://tinnhiemmang.vn/lien-he), no date shown; accessed 2026-12-10.

### 4.2 khonggianmang.vn and canhbao.khonggianmang.vn

- [O] Neither name resolved on 2026-12-10, from our network or through the WebFetch tool. The domain still has name servers (CMC), but no address record was returned through a public resolver.
- **Unconfirmed:** whether the sites are retired, moved, or only reachable from Vietnam. Nothing about their API, feeds or terms could be read.

### 4.3 tinnhiemmang.vn (National Cybersecurity Center)

- [V] The site is "được xây dựng bởi Trung tâm An ninh mạng Quốc gia (NCA)". Source: [Tín nhiệm mạng home](https://tinnhiemmang.vn/), no date shown; accessed 2026-12-10.
- [V] A public blacklist page ("Danh sách đen") lists "125,608 địa chỉ giả mạo tổ chức bao gồm 125,169 website và 439 mạng xã hội" (125,608 addresses impersonating organisations: 125,169 websites and 439 social accounts). It can be filtered by sector, status and type, and has a report form. Source: [Tín nhiệm mạng: Danh sách website lừa đảo](https://tinnhiemmang.vn/website-lua-dao), "Cập nhật ngày 10/12/2026"; accessed 2026-12-10.
- [O] The newest entries on the first page of that list were "Đã phát hiện ngày 18/02/2025" (detected 2025-02-18). The page header's "updated" date equals the access date. [A] The header may be generated on each request, and the public list may not have grown since February 2025, or may sort differently.
- **Not found:** an API, a download, a feed, or terms for reusing the list. The page source only shows internal calls for forms and search. The privacy policy covers registration data only, and names "Trung tâm Ứng cứu khẩn cấp không gian mạng Việt Nam" as the party storing it. Source: [Tín nhiệm mạng: Giới thiệu](https://tinnhiemmang.vn/gioi-thieu), no date shown; accessed 2026-12-10.
- [A] Scraping the list without permission would carry high legal and relationship risk. A formal written request to the National Cybersecurity Center is the route.

### 4.4 ChongLuaDao (chongluadao.vn)

- [V] Legal name "CHONG LUA DAO SOCIAL ENTERPRISE COMPANY LIMITED", enterprise code 0317043919, director Ngô Minh Hiếu, address 10/10 Street 30, Hiep Binh Ward, Ho Chi Minh City, email info@chongluadao.vn. Source: [ChongLuaDao: About us](https://chongluadao.vn/en/about), no date shown; accessed 2026-12-10.
- [V] Terms: "CLD's services and products are intended solely for personal, non-commercial purposes". Source: [ChongLuaDao Terms of Use](https://chongluadao.vn/en/posts/termsofuse), 2025-03-26; accessed 2026-12-10.
- [V] Denylist page: "This is only a random sample from Chống Lừa Đảo's database. For the complete list, authorities and businesses please contact via email. info@chongluadao.vn". Source: [ChongLuaDao Denylist](https://chongluadao.vn/en/database/denylist), no date shown; accessed 2026-12-10.
- [V] "CLD shares this threat data through public APIs with global partners such as Twitter/X, Microsoft Edge, Opera, Kaspersky, Avast, and others". Source: [How ChongLuaDao Operates](https://chongluadao.vn/en/posts/mechanism), 2025-03-26; accessed 2026-12-10. **Not found:** public documentation for those APIs.
- [V] Self-reported: denylist data "integrated into OpenDNS, NextDNS, Twitter, and many popular antivirus vendors" (home page). In November 2022 CLD integrated "threat intelligence into Cloudflare, Facebook, and Google Safe Browsing"; it became an APWG data contributor in September 2021. Sources: [ChongLuaDao home](https://chongluadao.vn/) and [About us](https://chongluadao.vn/en/about), no dates shown; accessed 2026-12-10. [A] If true, part of CLD's data may already reach Google's lists and APWG eCX.

### 4.5 Other Vietnamese public sources

- [S] The Ministry of Public Security's C06 department tells the public to check suspicious sites at tinnhiemmang.vn/website-lua-dao, built by the NCSC. Source: [Tuổi Trẻ / Saigon Times](https://tuoitre.vn/saigontimes/bo-cong-an-ra-mat-trang-web-nhan-dien-trang-web-lua-dao/), 2025-01-24; accessed 2026-12-10.
- [S] The public can also use the "Tin tức" (news) section of the VNeID app. Source: [VTC News](https://vtcnews.vn/cach-tra-cuu-website-lua-dao-don-gian-nhat-ar1015785.html), 2026-05-01; accessed 2026-12-10. **Not found:** a list, feed or API behind VNeID.
- **Not found:** a public list of fake bank sites or fraud accounts published by the Vietnam Banks Association (VNBA) or the State Bank of Vietnam. VNBA publishes warnings, not lists. Searched on 2026-12-10.
- **Unconfirmed:** the "nTrust" app and the 156 hotline appear in search summaries as scam-check tools. No primary source was read.
- ChongLuaDao's site links to nospam.vncert.vn (spam message reporting). Not reviewed.

### 4.6 Contact routes

| Source | Public feed or API | Reuse terms | Route |
|---|---|---|---|
| National Cybersecurity Center (tinnhiemmang.vn) | Not found | Not found | Written request to contact@nca.gov.vn, Cục An ninh mạng, Ministry of Public Security |
| ChongLuaDao | Not public | Personal, non-commercial only | info@chongluadao.vn ("authorities and businesses") |
| khonggianmang.vn | Could not be reached | Unknown | Same centre as tinnhiemmang.vn |

## 5. Vietnamese data rules

> **Summary for the owner's legal review. Not legal advice.**
> It summarises public texts only. The law texts were read in the Official Gazette (Công báo) where stated. Law 91/2025 was read only through an official explainer and a decree that cites it.

### 5.1 Which texts apply on 2026-12-10

| Text named in D8 | Status on 2026-12-10 | Source |
|---|---|---|
| Cybersecurity Law 2018 (24/2018/QH14) | **Ceased** on 2026-07-01 | [V] Law 116/2025/QH15, Article 44(2) |
| Decree 53/2022/NĐ-CP | Its parent law ceased. **Decree 333/2026/NĐ-CP** now details the same articles. Decree 333 does not state that Decree 53 is repealed; it refers to Decree 53 only in a transition clause. Exact status unconfirmed | [V] Decree 333/2026, Articles 1, 30, 31; [S] EY |
| Decree 13/2023/NĐ-CP | **Ceased** on 2026-01-01 | [V] Decree 356/2025/NĐ-CP, Article 42(2) |
| Law on Personal Data Protection (91/2025/QH15) | **In force** since 2026-01-01; passed 2025-06-26 | [S] explainer; [V] cited in Decree 356/2025 |
| New: Cybersecurity Law (116/2025/QH15) | In force since 2026-07-01; passed 2025-12-10 | [V] Law 116/2025, Article 44(1) |
| New: Decree 333/2026/NĐ-CP | In force since 2026-08-19 | [V] Decree 333/2026, Article 30 |
| New: Decree 356/2025/NĐ-CP | In force since 2026-01-01 | [V] Decree 356/2025, Article 42(1) |

Sources:
- Law 116/2025/QH15, Word file from [Công báo: Luật số 116/2025/QH15](https://congbao.chinhphu.vn/van-ban/luat-so-116-2025-qh15-468678.htm); accessed 2026-12-10.
- Decree 333/2026/NĐ-CP, dated 2026-08-19, [Công báo No. 499, 2026-09-04 (PDF)](https://congbaocdn.chinhphu.vn/180507251028987904/2026/9/4/470335-1787890927_v1_1788486330_signed.pdf); accessed 2026-12-10.
- Decree 356/2025/NĐ-CP, dated 2025-12-31, [Công báo No. 18, 2026-01-18 (PDF)](https://congbaocdn.chinhphu.vn/180507251028987904/2026/1/17/356signed-1768638052103952849513.pdf); accessed 2026-12-10.
- [S] Explainer "Tài liệu quán triệt nội dung cơ bản của Luật Bảo vệ dữ liệu cá nhân", author not shown, [hosted by Tien Giang University (PDF)](https://www.tgu.edu.vn/upload/files/Tailieu-gioithieu-LuatBaovedulieucanhan.pdf); accessed 2026-12-10.
- [S] [EY Vietnam: Decree 333/2026/NĐ-CP](https://www.ey.com/vi_vn/technical/tax/tax-and-law-updates/tin-nhanh-phap-ly-nghi-dinh-so-333-2026-nd-cp-quy-dinh-chi-tiet-mot-so-dieu-va-bien-phap-thi-hanh-luat-an-ninh-mang), 2026-09-18; accessed 2026-12-10. It says Decree 333 "kế thừa phần lớn khuôn khổ" (inherits most of the framework) of Decree 53.
- **Not read:** the official text of Law 91/2025/QH15. No Official Gazette copy was found; a third-party copy was a scanned image.

### 5.2 Data localisation and log keeping (Law 116/2025, Decree 333/2026)

Who is covered:
- [V] Law 116, Article 25(2) and (3) apply to "Doanh nghiệp trong nước và nước ngoài khi cung cấp dịch vụ trên mạng viễn thông, mạng Internet, các dịch vụ gia tăng trên không gian mạng tại Việt Nam" (domestic and foreign enterprises providing services on telecommunications networks, the Internet, or value-added services in cyberspace in Vietnam).
- [V] Decree 333, Article 3 defines these: services on telecom networks are "dịch vụ viễn thông, dịch vụ ứng dụng viễn thông" (telecom and telecom application services); services on the Internet are "dịch vụ Internet và dịch vụ nội dung thông tin trên mạng viễn thông di động"; value-added services in cyberspace are "dịch vụ viễn thông giá trị gia tăng" (value-added telecom services).

Duties:
- [V] Law 116, Article 25(2)(b): keep system logs ("lưu nhật ký hệ thống") for verification and investigation "trong thời gian theo quy định của pháp luật" (for the period set by law).
- [V] Law 116, Article 25(2)(d): store users' personal information and user-generated data, "bao gồm: tên tài khoản, thời gian sử dụng dịch vụ, thông tin thanh toán phí sử dụng dịch vụ, địa chỉ IP truy cập và các dữ liệu liên quan khác" (including account names, service usage time, payment information, accessing IP addresses and other related data), for the period set by law after the user stops using the service.
- [V] Law 116, Article 25(3): enterprises that collect or process users' personal information, relationship data or user-generated data in Vietnam must store it in Vietnam for the period set by the Government. "Doanh nghiệp ngoài nước quy định tại khoản này phải đặt chi nhánh hoặc văn phòng đại diện tại Việt Nam" (foreign enterprises must set up a branch or representative office).
- [V] Law 116, Article 41(5): enterprises providing services in cyberspace must identify the IP addresses of organisations and individuals using Internet services, and give this to the cybersecurity force. [V] Decree 333, Article 1(2) applies the IP identification mechanism to telecom and Internet service providers.
- [V] Decree 333, Article 16(6): system logs "phải bao gồm tối thiểu các thông tin về tài khoản người sử dụng dịch vụ, thời gian đăng nhập, đăng xuất, địa chỉ IP, cổng nguồn khi đăng nhập, đăng xuất và nhật ký xử lý thông tin được đăng tải" (must include at least user account information, login and logout times, IP address, source port at login and logout, and logs of handling posted information). They must be retrievable for at least 12 months.
- [V] Decree 333, Article 19(1): data to be stored in Vietnam is users' personal information and user-generated data: account name, usage time, credit card information, email address, "địa chỉ mạng (IP) đăng nhập, đăng xuất gần nhất" (IP address of the most recent login and logout), and the registered phone number.
- [V] Decree 333, Article 19(2): "Doanh nghiệp trong nước lưu trữ dữ liệu quy định tại khoản 1 Điều này tại Việt Nam" (domestic enterprises store this data in Vietnam).
- [V] Decree 333, Articles 19(3) and 20(1): a foreign enterprise in listed sectors (including "ứng dụng trực tuyến", online applications) must store the data in Vietnam and open a branch or office only after its service is used for violations, it has received three written requests within six months without remedy, and the Minister of Public Security decides so. It then has 12 months to comply, and keeps data for at least 24 months.
- [V] Decree 333, Article 20(3): system logs under Law 116, Article 25(2)(b) are kept "tối thiểu là 12 tháng" (at least 12 months).

### 5.3 Personal data (Law 91/2025, Decree 356/2025)

- [S] Personal data "là dữ liệu số hoặc thông tin dưới dạng khác xác định hoặc giúp xác định một con người cụ thể" (is digital data or information in other form that identifies, or helps identify, a specific person). Source: explainer (5.1).
- [S] "Dữ liệu cá nhân sau khi khử nhận dạng không còn là dữ liệu cá nhân" (personal data after de-identification is no longer personal data). Source: explainer.
- [S] Processing includes "thu thập" (collection), analysis, encryption, deletion and "hoạt động khác tác động đến dữ liệu cá nhân" (other activities affecting personal data). Source: explainer.
- [S] Cross-border transfer includes using "nền tảng ở ngoài lãnh thổ ... để xử lý dữ liệu cá nhân được thu thập tại Việt Nam" (a platform outside Vietnam to process personal data collected in Vietnam). The transferring party must file an impact assessment dossier with the authority within 60 days of the first transfer. Source: explainer.
- [S] Small enterprises and start-ups may opt out of the processing impact assessment and the data-protection officer duty for 5 years, unless they process sensitive data or data of large numbers of people. Source: explainer. [V] Decree 356, Article 41 sets the threshold at 100,000 data subjects.
- [V] Decree 356, Article 3 lists basic personal data: name, birth date, sex, addresses, nationality, image, phone and ID numbers, marital status, family relations, "Thông tin về tài khoản số của cá nhân" (digital account information), and "Các thông tin khác gắn liền với một con người cụ thể hoặc giúp xác định một con người cụ thể" (other information linked to or helping identify a specific person).
- [V] Decree 356, Article 4(1)(l) lists as sensitive: "Dữ liệu theo dõi hành vi, hoạt động sử dụng dịch vụ viễn thông, mạng xã hội, dịch vụ truyền thông trực tuyến và các dịch vụ khác trên không gian mạng" (data tracking behaviour and activity in using telecom, social network, online media and other cyberspace services). Article 4(2) requires access limits and security measures for sensitive data.
- [S] Decree 13/2023 listed "dữ liệu phản ánh hoạt động, lịch sử hoạt động trên không gian mạng" (activity history in cyberspace) as basic data; Decree 356 removed it from that list and added behaviour-tracking data to the sensitive list. Source: [EY Vietnam: Decree 356/2025/NĐ-CP](https://www.ey.com/vi_vn/technical/tax/tax-and-law-updates/nghi-dinh-so-356-2025-nd-cp-quy-dinh-chi-tiet-mot-so-dieu-va-bien-phap-thi-hanh-luat-bao-ve-du-lieu-ca-nhan), date not shown on the page (EY's English version is titled March 2026); accessed 2026-12-10.

### 5.4 Are IP addresses personal data?

- [V] **No text read names IP addresses as personal data.** Decree 356, Articles 3 and 4 do not mention them.
- [V] Law 116, Article 25(2)(d) lists "địa chỉ IP truy cập" among users' personal information and user-generated data that covered services must store.
- [V] Decree 333, Articles 21 to 23 require telecom and Internet providers to link each IP address to subscriber details (including the person's full name) and provide this to the cybersecurity force.
- [A] An IP address can therefore help identify a specific person when combined with provider records, which is the test in the definition. Treating IP addresses as personal data is the safer reading. A record that links an IP address to looked-up URL prefixes and times could also count as behaviour-tracking data, which Decree 356 treats as sensitive.

### 5.5 What a no-logging policy changes [A]

- **What it reduces.** If the server never stores IP addresses or prefixes, there is no stored personal or tracking data to breach, retain, export or answer access requests about.
- **What it does not remove.** The server still receives each IP address in memory to answer the request and for rate limiting. "Processing" includes collection and "other activities affecting personal data", so the server probably still processes personal data, briefly. A privacy notice and a lawful basis are still needed.
- **Hosting outside Vietnam.** If IP addresses are personal data, processing them on a server outside Vietnam is a cross-border transfer under Law 91, with an impact assessment dossier, even without logs.
- **Possible conflict with log duties.** If VietBrowser's security server counts as a covered service, Law 116, Article 25(2)(b) and Decree 333, Articles 16(6) and 20(3) require system logs with IP addresses for at least 12 months. A strict no-logging policy would then conflict with the law. For a domestic enterprise, the data would also have to be stored in Vietnam (Decree 333, Article 19(2)).
- **Why it may not apply.** The log contents in Decree 333, Article 16(6) are built around user accounts, logins and posted content. The security server has no accounts, logins or posts. Whether a free, account-less lookup service built into a browser is a "telecom application service" or "value-added telecom service" is a legal question.

### 5.6 Questions for the lawyer

1. Is a free hash-prefix and breach-range lookup service, with no user accounts, a covered service under Law 116, Article 25(2) and (3) and Decree 333, Article 3?
2. If yes, does the 12-month system-log duty apply to it, and what must the log contain when there are no accounts or logins?
3. Does it matter whether the operating company is Vietnamese or foreign, and where the server is hosted?
4. Are IP addresses, held only in memory, personal data being "processed" under Law 91? Are short-lived rate-limit counters personal data?
5. If the server is outside Vietnam, is an impact assessment dossier for cross-border transfer required? Does the 5-year small-enterprise exemption cover it?
6. Is a hash prefix of a URL personal data when received together with an IP address?
7. What status does Decree 53/2022 have after 2026-07-01?
8. What is needed to receive the National Cybersecurity Center's blacklist, and can a foreign entity receive it?

## 6. Side questions

### 6.1 Does Cốc Cốc publish a Linux build?

- [V] **Yes, as an experimental build.** The official download page shows "Cốc Cốc browser download for Linux", with "Ubuntu, Debian" and "Fedora", each labelled "Experimental". The buttons read "Download Cốc Cốc (.deb)" and offer .rpm. Windows, macOS, iOS and Android are labelled "Official version". Source: [Cốc Cốc download](https://coccoc.com/en/download), no date shown; accessed 2026-12-10.
- [O] The page served a Linux layout to a Linux browser user agent. It may differ for other platforms.
- [V] The home page FAQ lists only Windows 10 or later and macOS 10.11 or later for computers. Source: [Cốc Cốc home](https://coccoc.com/), no date shown; accessed 2026-12-10.
- The package itself was not downloaded or tested.

### 6.2 Building an internal test set from OpenPhish and URLhaus

**OpenPhish community feed.**
- [V] Research is allowed only if "such research does not support your organization's business operations". Commercial purposes include "detection ... product development ... customer protection". Disclosure to third parties needs written permission. Source: [OpenPhish Terms of Use](https://openphish.com/terms.html), no date shown; accessed 2026-12-10.
- [V] The Academic Use Program requires an accredited academic institution and forbids commercial use. Source: [OpenPhish Academic Use Program](https://openphish.com/academic_use.html), no date shown; accessed 2026-12-10.
- [A] Measuring VietBrowser's detection supports a business. Using the community feed for this needs OpenPhish's written consent. The paid feed lists "Test your proprietary software or detection engine" as a use ([OpenPhish Knowledge Base](https://openphish.com/kb.html); accessed 2026-12-10).

**URLhaus.**
- [V] Free use is for "not-for-profit purposes". Commercial use "may require a paid subscription". Derivative works need consent. High-volume automated harvesting is forbidden. Source: [abuse.ch Terms of Use](https://abuse.ch/terms-of-use/), last updated 2026-10-21; accessed 2026-12-10.
- **Not found:** any statement about test sets or benchmarking.
- [A] A test set built by a commercial browser vendor probably falls under commercial use. Ask Spamhaus. URLhaus has no phishing URLs (section 2.2), so it suits only a malware-download measure.

**Feeds that allow it.** [V] CERT Polska allows "any purpose, including commercial purposes". [V] PhishTank allows commercial use. Sources in section 2.2. [A] Both are weak on Vietnamese targets, so the D7 Vietnamese set still needs Vietnamese sources.

## 7. Answers to design assumptions

| Where | Assumption | Status |
|---|---|---|
| D2 | [A] Web Risk terms allow serving its data to our clients this way | **Still open.** Web Risk docs: "must not be redistributed"; Cloud terms 3.3(c) ban distribution, but 1.1 allows building Web Risk into a customer application for end users. Needs Google's written confirmation (1.3) |
| D2, Risks | "Web Risk terms or price" | **Corrected:** `hashes.search` has no free tier and costs USD 50.00 per 1,000 calls; `computeDiff` is free; above 100,000 calls a month, sources say "Contact sales" (1.2) |
| D2 | Vietnamese entries merged into the same lists | **Corrected:** Web Risk forbids Google attribution on warnings from non-Google data, and requires it on Google-derived ones. Merged lists need per-entry source tracking and conditional attribution (1.5) |
| D2 | "Learn more" points to VietBrowser's help page | **Corrected:** for Google-derived warnings, Web Risk requires a link to antiphishing.org, Google Search Central or the Unwanted Software Policy (1.3) |
| D2 | [A] exact list set in V4 `GetListsToCheck` | **Still open** (code check, not researched here). Related: Web Risk has no billing list type (1.1) |
| D2 | [A] Vietnamese strings complete for every Safe Browsing page | **Still open** (not researched here) |
| D2, Alt. (c) | Consumer Safe Browsing API forbids commercial use | **Confirmed**, unless there is "a separate agreement with Google" (1.4) |
| D4 | (a) Pwned Passwords range API is free, needs no key | **Confirmed.** Also no rate limit and no attribution required. Commercial use and use for third parties allowed (3.1, 3.2) |
| D4 | `Add-Padding: true` | **Confirmed**, with a note: docs say responses are padded to 800 to 1,000 records, but real ranges are now about 1,900 to 2,500 records, and padding adds about 150 to 200 zero-count rows (3.1) |
| D4 | [A] (b) hosted copy: "tens of gigabytes", size and licence | **Corrected:** about 2.2 billion hashes and about 80 to 100 GB of text, by our estimate. Licence: HIBP terms allow downloadable hash sets "for any lawful purpose, including within commercial products". **Still open:** the "substantially similar service" clause, for a range endpoint of our own (3.2, 3.3) |
| D4 | [A] hook point in `BulkLeakCheckService` | **Still open** (not researched here) |
| D7 | [A] Cốc Cốc has a Linux build | **Confirmed**, as "Experimental" .deb and .rpm (6.1) |
| D7 | Test sets from global open feeds | **Corrected:** OpenPhish's community feed and URLhaus's free tier do not clearly allow a commercial vendor's test set. CERT Polska and PhishTank do (6.2) |
| D8 | [A] legal review: Cybersecurity Law, Decree 53/2022, personal-data law and decrees | **Corrected:** Cybersecurity Law 2018 ceased on 2026-07-01 (now Law 116/2025/QH15). Decree 53/2022 is replaced in substance by Decree 333/2026 (status unconfirmed). Decree 13/2023 ceased on 2026-01-01 (now Decree 356/2025). Law 91/2025/QH15 in force since 2026-01-01 (5.1) |
| D8 | "no IP addresses ... are logged on the lookup endpoints" | **Still open:** Law 116, Article 25(2)(b) and Decree 333, Articles 16(6) and 20(3) require covered services to keep logs with IP addresses for at least 12 months. Whether the security server is covered is the key legal question (5.2, 5.5) |
| D8 | IP addresses may be personal data | **Still open.** No text read names them. Law 116 treats access IPs as user data; [A] treat them as personal data (5.4) |
| D8 | Agreements with NCSC and ChongLuaDao | **Still open.** No public feeds or reuse terms. Routes: contact@nca.gov.vn (National Cybersecurity Center, Ministry of Public Security) and info@chongluadao.vn. NCSC is now part of VNCERT under that centre (4.1, 4.6) |
| D8 | [A] Python throughput measured under load | **Still open** (not researched here) |

## 8. Options for decision 0.2

These tables list options. They do not choose one. Costs are as published on 2026-12-10; "not published" means a quote is needed. Effort is a rough guide [A].

### 8.1 Global feed

| Option | Cost | Terms risk | Effort |
|---|---|---|---|
| Web Risk Update API behind our server | `computeDiff` free; `hashes.search` USD 50.00 per 1,000 (USD 100 for 2,000 a month; USD 2,500 for 50,000); above 100,000 a month "Contact sales" | **High** until Google confirms the architecture in writing; attribution and "learn more" rules apply | Medium: translate Web Risk to v4, cache full hashes, per-source attribution in the client |
| Safe Browsing v4 under a separate agreement with Google | Not published | Low if an agreement exists; availability unconfirmed | Low to medium: closest to Chromium's own protocol |
| OpenPhish Premium | Not published; annual flat fee; 14-day trial | Medium: the agreement must cover hashing URLs into browser lists | Medium: URL-to-v4 list builder |
| Netcraft feeds | Not published | Medium: terms not public; Netcraft says it supplies browser programs | Medium |
| APWG eCX membership | USD 7,500 or 15,000 a year (tiers with the phish data module) | Medium: data sharing agreement not public | Medium; also a channel to contribute Vietnamese reports |
| PhishTank | Free | Low to medium: commercial use allowed; end-user redistribution not addressed; no new accounts, so no app key | Low to medium; hourly updates |
| CERT Polska (plus URLhaus for malware) | Free; URLhaus commercial price not published | CERT Polska low; URLhaus medium | Low; little coverage of Vietnamese targets |
| GitHub aggregators (Phishing.Database, Phishing Army) | Free | **High:** upstream sources include non-commercial feeds or are undocumented | Low |

### 8.2 Vietnamese sources

| Option | Cost | Terms risk | Effort |
|---|---|---|---|
| National Cybersecurity Center blacklist (tinnhiemmang.vn), by agreement | Not published | Unknown: no reuse terms found; scraping without permission is high risk | Medium to high: formal request to a Ministry of Public Security body; may need a Vietnamese entity [A] |
| ChongLuaDao denylist, by agreement | Not published | Medium: public terms are personal and non-commercial, so a written agreement is required | Medium: email request |
| VietBrowser's own reports (users, public news) | Staff time | Low | High and ongoing; slow to reach coverage |
| APWG eCX (CLD says it contributes) | As in 8.1 | As in 8.1 | As in 8.1; coverage of Vietnamese brands unconfirmed |

### 8.3 Breach-check source

| Option | Cost | Terms risk | Effort |
|---|---|---|---|
| (a) Forward to the Pwned Passwords range API and cache ranges | No API fee; our server's bandwidth only | Low: commercial and third-party use allowed, no key, no rate limit; HIBP's "substantially similar service" clause is a small open point | Low |
| (b) Host the Pwned Passwords data | No data fee; about 80 to 100 GB storage (our estimate); full download is about 1 million API calls, later runs are incremental | Low to medium: same clause, closer to its wording | Medium: storage, refresh job, range server |
| (a) now, (b) later as fallback | As (a), then (b) | As above | Low at first |

## 9. Claims not confirmed from a primary source

- Web Risk: whether our server may pass Web Risk-derived prefixes and full hashes to browser installs. The documents conflict; only Google can confirm.
- Web Risk price above 100,000 `hashes.search` calls a month: the pricing page and the product page disagree.
- Pwned Passwords record count (about 2.2 billion) and size (about 80 to 100 GB): our estimate from four sampled ranges. HIBP publishes no current figures.
- HIBP: whether a VietBrowser range endpoint is "a similar service". Needs HIBP's answer.
- PhishTank: redistribution terms (Cisco EULA not reviewed); when registration reopens.
- APWG eCX: data sharing agreement terms; "$" assumed to be USD.
- Phishing.Database: upstream sources.
- NCSC merger into VNCERT, A05's renaming, and the Ministry of Public Security's takeover: news sources only.
- khonggianmang.vn and canhbao.khonggianmang.vn: could not be reached, so nothing about them is confirmed.
- tinnhiemmang.vn list: whether it still grows (newest visible entry 2025-02-18).
- Law 91/2025/QH15: text read only through an explainer of unknown authorship and Decree 356's references.
- Decree 53/2022: current status.
- nTrust app and the 156 hotline: search summaries only.
- ChongLuaDao's integrations with Google Safe Browsing, Microsoft Edge and others: self-reported.

## Source list

All accessed 2026-12-10.

| Source | Date shown |
|---|---|
| [Web Risk pricing](https://cloud.google.com/web-risk/pricing) | none |
| [Web Risk product page](https://cloud.google.com/security/products/web-risk) | none |
| [Overview of Web Risk](https://docs.cloud.google.com/web-risk/docs/overview) | last updated 2026-12-03 |
| [Using the Update API](https://docs.cloud.google.com/web-risk/docs/update-api) | last updated 2026-12-03 |
| [Web Risk Lists](https://docs.cloud.google.com/web-risk/docs/lists) | last updated 2026-12-03 |
| [Web Risk Caching](https://docs.cloud.google.com/web-risk/docs/caching) | last updated 2026-12-03 |
| [Web Risk Request Frequency](https://docs.cloud.google.com/web-risk/docs/request-frequency) | last updated 2026-12-03 |
| [Web Risk Extended Coverage](https://docs.cloud.google.com/web-risk/docs/extended-coverage) | last updated 2026-12-03 |
| [Web Risk User warnings](https://docs.cloud.google.com/web-risk/docs/user-warnings) | last updated 2026-12-03 |
| [Web Risk ThreatType](https://docs.cloud.google.com/web-risk/docs/reference/rest/v1/ThreatType) | last updated 2026-05-11 |
| [Web Risk quickstart](https://docs.cloud.google.com/web-risk/docs/quickstart) | none |
| [Google Cloud Terms of Service](https://cloud.google.com/terms) | last modified 2026-12-04 |
| [Google Cloud Service Specific Terms](https://cloud.google.com/terms/service-terms) | last modified 2026-12-07 |
| [Safe Browsing APIs (v4)](https://developers.google.com/safe-browsing/v4) | last updated 2026-03-10 |
| [Safe Browsing Terms of Service](https://developers.google.com/safe-browsing/terms) | last modified 2025-11-20 |
| [PhishTank FAQ](https://phishtank.org/faq.php), [Developer Information](https://phishtank.org/developer_info.php), [API Information](https://phishtank.org/api_info.php), [Registration](https://phishtank.org/register.php) | none |
| [OpenPhish home](https://openphish.com/), [Feeds](https://openphish.com/phishing_feeds.html), [Terms](https://openphish.com/terms.html), [Knowledge Base](https://openphish.com/kb.html), [Academic Use](https://openphish.com/academic_use.html) | none |
| [openphish/public_feed](https://github.com/openphish/public_feed) | pushed 2026-12-10 |
| [abuse.ch Terms of Use](https://abuse.ch/terms-of-use/) | effective 2025-11-04, updated 2026-10-21 |
| [URLhaus API](https://urlhaus.abuse.ch/api/), [URLhaus About](https://urlhaus.abuse.ch/about/) | none |
| [Spamhaus DBL](https://www.spamhaus.org/blocklists/domain-blocklist/), [DNSBL Terms](https://www.spamhaus.org/blocklists/dnsbl-fair-use-policy/), [Data Query Service](https://www.spamhaus.com/product/data-query-service/) | none |
| [Netcraft Threat Feeds](https://www.netcraft.com/platform/threat-intelligence-feeds/) | none |
| [APWG Membership](https://apwg.org/membership/), [APWG eCX](https://apwg.org/ecx/) | none |
| [CERT Polska Warning List](https://cert.pl/en/warning-list/) | none |
| [Phishing.Database](https://github.com/Phishing-Database/Phishing.Database) | pushed 2026-12-09 |
| [Phishing Army licensing](https://phishing.army/license/), [sources](https://phishing.army/sources/) | none |
| [PhishStats](https://phishstats.info/) | none |
| [Cloudflare Intel APIs](https://developers.cloudflare.com/security-center/intel-apis/), [Indicator Feeds](https://developers.cloudflare.com/security-center/indicator-feeds/) | none |
| [Yandex Safe Browsing API terms](https://yandex.ru/legal/yandex_sb_api/?lang=en) | none |
| [HIBP API v3](https://haveibeenpwned.com/API/v3) | none |
| [HIBP Terms of Use](https://haveibeenpwned.com/TermsOfUse) | last updated 2026-10-27 |
| [Pwned Passwords](https://haveibeenpwned.com/Passwords) | none |
| [PwnedPasswordsDownloader](https://github.com/HaveIBeenPwned/PwnedPasswordsDownloader) | pushed 2026-11-12 |
| [Troy Hunt: 2 Billion Email Addresses](https://www.troyhunt.com/2-billion-email-addresses-were-exposed-and-we-indexed-them-all-in-have-i-been-pwned/) | 2025-11-05 |
| [Troy Hunt: 630 Million More Pwned Passwords](https://www.troyhunt.com/processing-630-million-more-pwned-passwords-courtesy-of-the-fbi/) | 2025-12-13 |
| [Tín nhiệm mạng home](https://tinnhiemmang.vn/), [Danh sách website lừa đảo](https://tinnhiemmang.vn/website-lua-dao), [Giới thiệu](https://tinnhiemmang.vn/gioi-thieu), [Liên hệ](https://tinnhiemmang.vn/lien-he) | list "updated" 10/12/2026 |
| [ChongLuaDao home](https://chongluadao.vn/), [About](https://chongluadao.vn/en/about), [Denylist](https://chongluadao.vn/en/database/denylist) | none |
| [ChongLuaDao Terms of Use](https://chongluadao.vn/en/posts/termsofuse), [Mechanism](https://chongluadao.vn/en/posts/mechanism) | 2025-03-26 |
| [Nhân Dân](https://nhandan.vn/post-871684.html) | 2025-04-11 |
| [VnEconomy](https://vneconomy.vn/chuyen-nhiem-vu-bao-dam-an-toan-thong-tin-mang-tu-bo-thong-tin-va-truyen-thong-ve-bo-cong-an.htm) | 2025-02-28 |
| [LSVN](https://lsvn.vn/doi-ten-cuc-an-ninh-mang-va-phong-chong-toi-pham-su-dung-cong-nghe-cao-a179209.html) | 2026-09-16 |
| [Tuổi Trẻ / Saigon Times](https://tuoitre.vn/saigontimes/bo-cong-an-ra-mat-trang-web-nhan-dien-trang-web-lua-dao/) | 2025-01-24 |
| [VTC News](https://vtcnews.vn/cach-tra-cuu-website-lua-dao-don-gian-nhat-ar1015785.html) | 2026-05-01 |
| [Công báo: Law 116/2025/QH15](https://congbao.chinhphu.vn/van-ban/luat-so-116-2025-qh15-468678.htm) | passed 2025-12-10 |
| [Công báo No. 499: Decree 333/2026/NĐ-CP](https://congbaocdn.chinhphu.vn/180507251028987904/2026/9/4/470335-1787890927_v1_1788486330_signed.pdf) | decree 2026-08-19; gazette 2026-09-04 |
| [Công báo No. 18: Decree 356/2025/NĐ-CP](https://congbaocdn.chinhphu.vn/180507251028987904/2026/1/17/356signed-1768638052103952849513.pdf) | decree 2025-12-31; gazette 2026-01-18 |
| [Explainer on Law 91/2025/QH15 (PDF)](https://www.tgu.edu.vn/upload/files/Tailieu-gioithieu-LuatBaovedulieucanhan.pdf) | none |
| [EY: Decree 333/2026](https://www.ey.com/vi_vn/technical/tax/tax-and-law-updates/tin-nhanh-phap-ly-nghi-dinh-so-333-2026-nd-cp-quy-dinh-chi-tiet-mot-so-dieu-va-bien-phap-thi-hanh-luat-an-ninh-mang) | 2026-09-18 |
| [EY: Decree 356/2025](https://www.ey.com/vi_vn/technical/tax/tax-and-law-updates/nghi-dinh-so-356-2025-nd-cp-quy-dinh-chi-tiet-mot-so-dieu-va-bien-phap-thi-hanh-luat-bao-ve-du-lieu-ca-nhan) | not shown |
| [Cốc Cốc download](https://coccoc.com/en/download), [Cốc Cốc home](https://coccoc.com/) | none |
