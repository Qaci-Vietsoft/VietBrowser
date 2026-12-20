# Browser health

> **Draft.** The Health panel is still being checked on Windows and macOS, and its icon may change. A Vietnamese version is in [health.vi.md](health.vi.md).

The Health panel shows in one place how hard your computer and VietBrowser are working, which tabs and extensions use the most, and a few ways to lighten the load.

## Opening it

- Press the **Health** button in the toolbar. It is there when you install VietBrowser. Press it again, or press Esc, to close the panel.
- If you have unpinned the button, open the app menu, then **More tools > Browser health**.
- In the panel, **See details** opens the full Health page, `chrome://vietbrowser-health`.

## What it shows

**A status line.** It reads **Running smoothly**, **A little slow** or **Overloaded**. When it is not running smoothly, it says why, for example "A tab is using a lot of CPU", "Your computer is low on memory", "Your disk is almost full" or "Your battery is low".

When the status becomes **Overloaded**, the Health button shows a red dot, even with the panel closed. Hold the pointer over the button to see the cause. The dot goes away when things recover or when you open the panel. VietBrowser shows this dot instead of Chromium's separate performance alert.

**One card for each part of your computer**, each with its icon and its number:
- **Memory:** memory in use out of the total, and under it, **Browser**: how much VietBrowser uses.
- **CPU:** processor use, and under it, VietBrowser's share.
- **Disk:** free space on the disk that holds your VietBrowser data.
- **Battery**, if the computer has one: its level, whether it is charging, and the time left when the system reports it.

The buttons and switches that help sit on the card they help with (see below). A button appears only when it can do something: you will not see a greyed-out button.

**The heaviest tabs and extensions:** the five that use the most memory. Press the **CPU** column heading to see the five that use the most CPU instead, and **Memory** to go back.

The full Health page shows the same cards, with a short line of how each changed while the page was open. Its cards add VietBrowser's graphics memory and its current download and upload speed. Below them, one table lists every tab and extension; the browser's other parts are one row at the end. Sort it by memory, CPU or network use. With more than one window, a column says which window each tab is in. The page also links to the Task Manager (which breaks the other parts down), Settings > Performance and Delete browsing data.

**What it does not show:**
- other apps or their processes;
- incognito tabs one by one: they appear as one row with their number and total use, without titles or addresses;
- tabs of your other profiles one by one: each profile is one row with its name and total use;
- the graphics processor (GPU) use and network speed of the whole computer.

## What you can do

- **Put a tab to sleep.** The tab stays in the tab strip and gives back its memory. It reloads when you select it. The tab you are looking at cannot be put to sleep. Some tabs are kept awake, for example a tab that plays sound, uses the camera, microphone or screen sharing, or has a form you have not sent. For these the panel says why instead of offering the button.
- **Sleep N inactive tabs**, on the Memory card. One button puts every background tab that can sleep to sleep. Before you press it, it shows how many tabs and about how much memory. It appears only when some tab can sleep.
- **Close N duplicate tabs**, above the cards, only when you have some. Tabs with exactly the same address, including the part after "#", count as duplicates. VietBrowser keeps one of each: the tab you are looking at, otherwise a pinned tab, otherwise the one you used last. It never closes a pinned tab. A page that asks "Leave site?" keeps its tab if you choose to stay. For at least 10 seconds, **Undo** reopens the closed tabs where they were. After that, you can still find them in the History menu.
- **Clear cached files**, on the Disk card. The panel shows about how much space cached images and files take. Clearing them keeps your sign-ins, history, saved passwords and site data. To delete more, use Delete browsing data.
- **Memory Saver**, on the Memory card, and **Energy Saver**, on the Battery card. These switches are the same settings as in Settings > Performance. Energy Saver appears only on a computer with a battery. If your organization manages a setting, its switch is shown but cannot be changed.

These actions touch only VietBrowser's own tabs and data. They never close, delete or change other apps or their files.

## What it keeps and sends

- VietBrowser measures these values **only while the panel is open or the Health page is on screen**, and stops within 2 seconds after you close it.
- It **writes nothing to disk**: no values, tab titles or addresses. The short trends on the Health page are kept in memory and are gone when you close the page.
- It **sends nothing anywhere**. The panel and the page load everything from inside VietBrowser and make no network request. Web pages cannot open or read them.
