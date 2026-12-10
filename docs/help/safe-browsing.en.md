# Protection from scam sites and leaked passwords

> **Draft.** VietBrowser has not yet chosen its threat-data providers or the address of its security server. This page names them once they are chosen. A Vietnamese version is in [safe-browsing.vi.md](safe-browsing.vi.md).

## What VietBrowser protects you from

- **Scam and phishing sites.** Before a page on a known scam or phishing site opens, VietBrowser shows a red warning page instead. The main button takes you back to safety.
- **Malware.** VietBrowser warns you before you open a site known to spread malware, and holds back a download from a known malware address.
- **Leaked passwords.** When you sign in to a site, VietBrowser checks whether that password has appeared in a known data leak. If it has, VietBrowser tells you to change it. A leaked password does not mean that your account was broken into. It means the password is known to attackers and should not be used anywhere.

Both protections are on when you install VietBrowser. You can turn them off:

- scam and malware warnings: **Settings > Privacy and security > Security**, then **No protection**;
- leaked-password warnings: **Settings > Privacy and security > Security**, then turn off **Warn you if a password was compromised in a data breach**.

## What is sent, and to whom

### Checking the sites you open

VietBrowser keeps lists of dangerous sites **on your device**. It checks each address you open against these lists without sending anything.

- **Updates.** About once an hour, VietBrowser downloads changes to the lists from VietBrowser's security server. The request names the lists and their current version on your device, and the browser's name and version. It contains nothing about the sites you visited.
- **Lookups.** Sometimes part of an address matches an entry on the device. VietBrowser then asks the security server for the full entries that start the same way. The request carries only the first 4 bytes of a hash of the address, which many unrelated addresses share. It never carries the address itself.

### Checking your passwords

VietBrowser turns the password into a SHA-1 hash, a fixed string of 40 characters, and sends **only the first 5 characters** to VietBrowser's security server. The server answers with the endings of every leaked password hash that starts with those 5 characters. It also adds random filler entries, so that the size of the answer reveals nothing. VietBrowser compares the endings **on your device**.

Your username, the site, the password and the rest of its hash are never sent.

The security server looks up the 5 characters in the Pwned Passwords collection of leaked passwords (haveibeenpwned.com). This is VietBrowser's current plan, still under review. The service sees only the 5 characters and the security server's own address, never yours.

### What the security server keeps

The security server does not log your IP address, the sites you visit, full addresses, passwords or password hashes. It keeps counts of requests and errors so that it can be run reliably.

### Where the lists come from

The security server builds the lists from global phishing and malware feeds and from Vietnamese scam reports. Your browser contacts only VietBrowser's security server, never the providers. The providers' names will be listed here once they are chosen.

## A site was blocked by mistake

On the warning page, choose **Details**, then **Let us know**. A new tab opens a page on VietBrowser's security server. It shows which list has the address and where the entry came from, and lets you report the address as safe. On a malware warning, the link in **Details** that says the site was found by VietBrowser's protection opens the same page.

Nothing about the warning is sent until you open one of these links. Opening one sends the blocked address to VietBrowser's security server as part of the page's address, as any page visit would; the server does not log it. The address is kept, with your comment, only if you send the report.

You can still open the site at your own risk. On the warning page, choose **Details**, then the link to visit the site.
