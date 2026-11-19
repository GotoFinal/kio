/*
    This file is part of the KDE project
    SPDX-FileCopyrightText: 2008 Peter Penz <peter.penz@gmx.at>
    SPDX-FileCopyrightText: 2008 George Goldberg <grundleborg@googlemail.com>
    SPDX-FileCopyrightText: 2009 David Faure <faure@kde.org>

    SPDX-License-Identifier: LGPL-2.0-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "kfileitemlistproperties.h"

#include <kfileitem.h>
#include <kprotocolmanager.h>

#include <QFileInfo>
#include <QVarLengthArray>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#include <unistd.h>
#endif

class KFileItemListPropertiesPrivate : public QSharedData
{
public:
    KFileItemListPropertiesPrivate()
        : m_isDirectory(false)
        , m_isFile(false)
        , m_supportsReading(false)
        , m_supportsDeleting(false)
        , m_supportsWriting(false)
        , m_supportsMoving(false)
        , m_isLocal(true)
    {
    }
    void setItems(const KFileItemList &items);

    void determineMimeTypeAndGroup() const;

    KFileItemList m_items;
    mutable QString m_mimeType;
    mutable QString m_mimeGroup;
    bool m_isDirectory : 1;
    bool m_isFile : 1;
    bool m_supportsReading : 1;
    bool m_supportsDeleting : 1;
    bool m_supportsWriting : 1;
    bool m_supportsMoving : 1;
    bool m_isLocal : 1;
};

KFileItemListProperties::KFileItemListProperties()
    : d(new KFileItemListPropertiesPrivate)
{
}

KFileItemListProperties::KFileItemListProperties(const KFileItemList &items)
    : d(new KFileItemListPropertiesPrivate)
{
    setItems(items);
}

void KFileItemListProperties::setItems(const KFileItemList &items)
{
    d->setItems(items);
}

#ifndef Q_OS_WIN
// Answers "may the current user write to this local item?" from the permission bits
// that came with the listing, without asking the filesystem.
//
// It only ever answers "yes". Everything the bits cannot decide (no write bit for us,
// ACLs, symlinks, missing data, a privileged user) is left to KFileItem::isWritable().
class ListedPermissions
{
public:
    ListedPermissions()
        : m_euid(geteuid())
    {
        // Privileged users are not bound by the permission bits.
        m_usable = m_euid != 0;
    }

    bool grantWriting(const KFileItem &item)
    {
        if (!m_usable || item.isLink() || item.hasExtendedACL()) {
            return false;
        }
        const mode_t permissions = item.permissions();
        const int uid = item.userId();
        const int gid = item.groupId();
        if (permissions == KFileItem::Unknown || uid == -1 || gid == -1) {
            return false;
        }
        // The first class that matches decides, like the kernel does it.
        if (uid_t(uid) == m_euid) {
            return permissions & S_IWUSR;
        }
        if (isMemberOf(gid)) {
            return permissions & S_IWGRP;
        }
        return permissions & S_IWOTH;
    }

private:
    bool isMemberOf(gid_t gid)
    {
        if (!m_groupsLoaded) {
            m_groupsLoaded = true;
            m_groups.append(getegid());
            const int count = getgroups(0, nullptr);
            if (count > 0) {
                const qsizetype offset = m_groups.size();
                m_groups.resize(offset + count);
                const int read = getgroups(count, m_groups.data() + offset);
                m_groups.resize(offset + qMax(read, 0));
            }
        }
        return m_groups.contains(gid);
    }

    const uid_t m_euid;
    bool m_usable;
    bool m_groupsLoaded = false;
    QVarLengthArray<gid_t, 32> m_groups;
};
#endif

void KFileItemListPropertiesPrivate::setItems(const KFileItemList &items)
{
    const bool initialValue = !items.isEmpty();
    m_items = items;
    m_supportsReading = initialValue;
    m_supportsDeleting = initialValue;
    m_supportsWriting = initialValue;
    m_supportsMoving = initialValue;
    m_isDirectory = initialValue;
    m_isFile = initialValue;
    m_isLocal = true;
    m_mimeType.clear();
    m_mimeGroup.clear();

    // What a protocol supports is the same for all its URLs, and a selection
    // usually has one protocol, so remember the last one that was looked up.
    QString scheme;
    bool schemeKnown = false;
    bool protocolSupportsReading = false;
    bool protocolSupportsDeleting = false;
    bool protocolSupportsWriting = false;
    bool protocolSupportsMoving = false;

#ifndef Q_OS_WIN
    ListedPermissions listedPermissions;
    // Parent directory of the previous local item, with its trailing slash
    QString parentDirectory;
    bool parentDirectoryWritable = false;
    // Whether a local item of parentDirectory was already checked with KFileItem::isWritable()
    bool writingVerifiedInParentDirectory = false;
#endif

    for (const KFileItem &item : items) {
        if (!m_supportsReading && !m_supportsDeleting && !m_supportsWriting && !m_supportsMoving && !m_isDirectory && !m_isFile && !m_isLocal) {
            // No further item can change anything
            break;
        }

        const QUrl url = item.url();
        if (!schemeKnown || url.scheme() != scheme) {
            scheme = url.scheme();
            schemeKnown = true;
            protocolSupportsReading = KProtocolManager::supportsReading(url);
            protocolSupportsDeleting = KProtocolManager::supportsDeleting(url);
            protocolSupportsWriting = KProtocolManager::supportsWriting(url);
            protocolSupportsMoving = KProtocolManager::supportsMoving(url);
        }

        // Same as KFileItem::isMostLocalUrl(), without creating a QUrl for every item
        const QString localPath = item.localPath();
        const bool isLocalFile = item.isLocalFile();
        m_isLocal = m_isLocal && (isLocalFile || !localPath.isEmpty());
        m_supportsReading = m_supportsReading && protocolSupportsReading;
        m_supportsDeleting = m_supportsDeleting && protocolSupportsDeleting;
        m_supportsMoving = m_supportsMoving && protocolSupportsMoving;
        m_supportsWriting = m_supportsWriting && protocolSupportsWriting;

#ifndef Q_OS_WIN
        const bool checkParentDirectory = m_isLocal && (m_supportsDeleting || m_supportsMoving);
        const bool checkWriting = m_supportsWriting;
        if ((checkParentDirectory || (checkWriting && isLocalFile)) && !localPath.isEmpty()) {
            // Everything up to the last slash, like QUrl::RemoveFilename
            const qsizetype nameStart = localPath.lastIndexOf(QLatin1Char('/')) + 1;
            if (nameStart != parentDirectory.size() || !localPath.startsWith(parentDirectory)) {
                parentDirectory = localPath.left(nameStart);
                const QString directory = nameStart > 1 ? parentDirectory.chopped(1) : parentDirectory;
                parentDirectoryWritable = QFileInfo(directory).isWritable();
                writingVerifiedInParentDirectory = false;
            }
        } else if (checkParentDirectory || checkWriting) {
            // No local path to check
            parentDirectory.clear();
            parentDirectoryWritable = false;
            writingVerifiedInParentDirectory = false;
        }

        if (checkWriting) {
            // KFileItem::isWritable() asks the filesystem about every local file. On a network
            // mount that is a round trip per item, which blocks for seconds with thousands of
            // items. So it is asked for one item per directory: when that item is writable,
            // nothing about the filesystem as a whole (a read-only mount, ...) prevents writing,
            // and the permission bits of the listing decide for the other items. Items whose
            // permission bits don't grant writing are always checked with isWritable().
            const bool listedAsWritable = isLocalFile && !parentDirectory.isEmpty() && listedPermissions.grantWriting(item);
            if (!listedAsWritable || !writingVerifiedInParentDirectory) {
                m_supportsWriting = item.isWritable();
                if (listedAsWritable) {
                    writingVerifiedInParentDirectory = m_supportsWriting;
                }
            }
        }

        // For local files we can do better: check if we have write permission in parent directory
        // TODO: if we knew about the parent KFileItem, we could even do that for remote protocols too
        if (checkParentDirectory && !parentDirectoryWritable) {
            m_supportsDeleting = false;
            m_supportsMoving = false;
        }
#else
        m_supportsWriting = m_supportsWriting && item.isWritable();
        if (m_isLocal && m_supportsDeleting) {
            if (!QFileInfo(url.toLocalFile()).isWritable())
                m_supportsDeleting = false;
        }
#endif
        if (m_isDirectory && !item.isDir()) {
            m_isDirectory = false;
        }

        if (m_isFile && !item.isFile()) {
            m_isFile = false;
        }
    }
}

KFileItemListProperties::KFileItemListProperties(const KFileItemListProperties &other)
    : d(other.d)
{
}

KFileItemListProperties &KFileItemListProperties::operator=(const KFileItemListProperties &other)
{
    d = other.d;
    return *this;
}

KFileItemListProperties::~KFileItemListProperties()
{
}

bool KFileItemListProperties::supportsReading() const
{
    return d->m_supportsReading;
}

bool KFileItemListProperties::supportsDeleting() const
{
    return d->m_supportsDeleting;
}

bool KFileItemListProperties::supportsWriting() const
{
    return d->m_supportsWriting;
}

bool KFileItemListProperties::supportsMoving() const
{
    return d->m_supportsMoving && d->m_supportsDeleting;
}

bool KFileItemListProperties::isLocal() const
{
    return d->m_isLocal;
}

KFileItemList KFileItemListProperties::items() const
{
    return d->m_items;
}

QList<QUrl> KFileItemListProperties::urlList() const
{
    return d->m_items.targetUrlList();
}

bool KFileItemListProperties::isDirectory() const
{
    return d->m_isDirectory;
}

bool KFileItemListProperties::isFile() const
{
    return d->m_isFile;
}

QString KFileItemListProperties::mimeType() const
{
    if (d->m_mimeType.isEmpty()) {
        d->determineMimeTypeAndGroup();
    }
    return d->m_mimeType;
}

QString KFileItemListProperties::mimeGroup() const
{
    if (d->m_mimeType.isEmpty()) {
        d->determineMimeTypeAndGroup();
    }
    return d->m_mimeGroup;
}

void KFileItemListPropertiesPrivate::determineMimeTypeAndGroup() const
{
    if (!m_items.isEmpty()) {
        m_mimeType = m_items.first().mimetype();
        m_mimeGroup = m_mimeType.left(m_mimeType.indexOf(QLatin1Char('/')));
    }
    for (const KFileItem &item : std::as_const(m_items)) {
        const QString itemMimeType = item.mimetype();
        // Determine if common MIME type among all items
        if (m_mimeType != itemMimeType) {
            m_mimeType.clear();
            const auto type = QStringView(itemMimeType).left(itemMimeType.indexOf(QLatin1Char('/')));
            if (m_mimeGroup != type) {
                m_mimeGroup.clear(); // MIME type groups are different as well!
            }
        }
    }
}
