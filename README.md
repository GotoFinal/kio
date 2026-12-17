Disclaimer: This fork is part of my Linux/VR setup to make it usable compared to my old Windows setup. Most fixes are designed to only work for me and my setup and to integrate with my other forks. Use at your own risk and expect it to not work for your needs. A lot of code is AI slop mess. My goal is to clean it up, commit by commit, and push upstream so that hopefully one day I don't need to have half of KDE and the VR stack forked just to make the system usable.  
My setup: Fedora, KDE, Nvidia. VR: BSB2. Mostly default setups.  
You can find full details on my current VR setup here: https://github.com/GotoFinal/linux-vr-setup

## List of changes

- **File dialog: New Folder in open dialogs, and side padding in the detail view** (bug 523171). KIO hid "New Folder" and disabled its shortcut in open and folder-picker dialogs. In a full detail view there is no empty space to right-click, and "Create New" on a folder's context menu creates the folder inside that folder, so there was no reliable way to create a folder in the current location with the mouse. The action is now kept, next to the Options menu. The detail view also gets padding on both sides like Dolphin's, which acts as empty background: clicking it deselects, and right-clicking it gives the current folder's menu.
- **KFileItemListProperties: don't ask the filesystem about every item.** Working out what can be done with a selection called `access()` for every file. On a network mount that is a round trip per file: selecting 22,000 files on SMB blocked the file manager for 4.4 s, and file managers do this several times per selection change. The filesystem is now asked about one item per folder, and the permission bits from the listing decide for the rest. Items those bits don't allow writing to, symlinks, items with ACLs and anything selected by root are still checked individually. 22,000 files on SMB now take 4 ms, 55,000 local files 6 ms instead of 95 ms.
- **Clipboard: read it once and find URLs with a hash.** KIO keeps file URLs on the clipboard up to date when files are renamed, moved or deleted. For each such file it parsed the whole clipboard, searched it linearly and wrote it back, which also made every other clipboard user read it again. With tens of thousands of files on the clipboard, moving or deleting 1,500 files froze the application and other file manager windows for many minutes. The clipboard is now parsed once, URLs are found through a hash, changes are made in place, and other applications are notified at most every 200 ms. A URL that is on the clipboard twice is now updated everywhere, not only the first time.
- **KFileItemActions: collect the MIME types only when a menu needs them.** Applications hand the selection to KFileItemActions on every selection change, and it looked up the MIME type of every item each time (reading files whose type isn't known yet), while most selection changes never lead to a menu. The types are now collected on first use.

My Dolphin and Ark forks (https://github.com/GotoFinal/dolphin, https://github.com/GotoFinal/ark) fix the other parts of the large selection slowdowns.

---

# KIO

Network transparent access to files and data

## Introduction

This framework implements almost all the file management functions you
will ever need. In fact, the KDE file manager (Dolphin) and the KDE
file dialog also uses this to provide its network-enabled file management.

It supports accessing files locally as well as via HTTP and FTP out of the
box and can be extended by plugins to support other protocols as well. There
is a variety of plugins available, e.g. to support access via SSH.

The framework can also be used to bridge a native protocol to a file-based
interface. This makes the data accessible in all applications using the KDE
file dialog or any other KIO enabled infrastructure.

