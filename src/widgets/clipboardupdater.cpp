/*
    This file is part of the KDE libraries
    SPDX-FileCopyrightText: 2013 Dawit Alemayehu <adawit@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "../utils_p.h"
#include "clipboardupdater_p.h"
#include "copyjob.h"
#include "deletejob.h"
#include "filecopyjob.h"
#include "simplejob.h"
#include <KUrlMimeData>

#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QMimeData>
#include <QPointer>
#include <QTimer>

#include <memory>

using namespace KIO;

static void overwriteUrlsInClipboard(KJob *job)
{
    CopyJob *copyJob = qobject_cast<CopyJob *>(job);
    FileCopyJob *fileCopyJob = qobject_cast<FileCopyJob *>(job);

    if (!copyJob && !fileCopyJob) {
        return;
    }

    QList<QUrl> newUrls;

    if (copyJob) {
        const auto srcUrls = copyJob->srcUrls();
        newUrls.reserve(srcUrls.size());
        for (const QUrl &url : srcUrls) {
            QUrl dUrl = copyJob->destUrl().adjusted(QUrl::StripTrailingSlash);
            dUrl.setPath(Utils::concatPaths(dUrl.path(), url.fileName()));
            newUrls.append(dUrl);
        }
    } else if (fileCopyJob) {
        newUrls << fileCopyJob->destUrl();
    }

    QMimeData *mime = new QMimeData();
    mime->setUrls(newUrls);
    QGuiApplication::clipboard()->setMimeData(mime);
}

namespace
{
// The URLs of the clipboard and where each of them is in the list
struct ClipboardUrls {
    QList<QUrl> urls; // a removed URL stays as an empty one until compact()
    QMultiHash<QUrl, qsizetype> positions;
    qsizetype removedCount = 0;

    explicit ClipboardUrls(const QList<QUrl> &list)
        : urls(list)
    {
        positions.reserve(urls.size());
        for (qsizetype i = 0; i < urls.size(); ++i) {
            positions.insert(urls.at(i), i);
        }
    }

    // A URL that is also the new URL of another one is still replaced only once
    bool replace(const QHash<QUrl, QUrl> &newUrlByUrl)
    {
        QList<std::pair<qsizetype, QUrl>> replacements;
        for (const auto &[url, newUrl] : newUrlByUrl.asKeyValueRange()) {
            if (url == newUrl) {
                continue;
            }
            for (auto [it, end] = positions.equal_range(url); it != end; ++it) {
                replacements.emplace_back(it.value(), newUrl);
            }
        }
        for (const auto &[position, newUrl] : std::as_const(replacements)) {
            QUrl &url = urls[position];
            positions.remove(url, position);
            url = newUrl;
            positions.insert(newUrl, position);
        }
        return !replacements.isEmpty();
    }

    bool remove(const QUrl &url)
    {
        bool found = false;
        while (true) {
            const auto it = positions.constFind(url);
            if (it == positions.cend()) {
                return found;
            }
            urls[it.value()] = QUrl();
            positions.erase(it);
            ++removedCount;
            found = true;
        }
    }

    void compact()
    {
        if (removedCount == 0) {
            return;
        }
        urls.removeAll(QUrl());
        removedCount = 0;
        positions.clear();
        for (qsizetype i = 0; i < urls.size(); ++i) {
            positions.insert(urls.at(i), i);
        }
    }
};

// Clipboard content whose URLs can still change after it was put on the clipboard.
// The data for the changed URLs is only created when somebody asks for it.
class UrlsMimeData : public QMimeData
{
    Q_OBJECT
public:
    explicit UrlsMimeData(const std::shared_ptr<ClipboardUrls> &urls)
        : m_urls(urls)
    {
    }

    void urlsChanged()
    {
        m_outdated = true;
    }

    bool hasFormat(const QString &mimeType) const override
    {
        update();
        return QMimeData::hasFormat(mimeType);
    }

    QStringList formats() const override
    {
        update();
        return QMimeData::formats();
    }

protected:
    QVariant retrieveData(const QString &mimeType, QMetaType preferredType) const override
    {
        update();
        return QMimeData::retrieveData(mimeType, preferredType);
    }

private:
    void update() const
    {
        if (!m_outdated) {
            return;
        }
        m_outdated = false;
        m_urls->compact();
        auto self = const_cast<UrlsMimeData *>(this);
        self->clear();
        if (!m_urls->urls.isEmpty()) {
            self->setUrls(m_urls->urls);
        }
    }

    const std::shared_ptr<ClipboardUrls> m_urls;
    mutable bool m_outdated = true;
};

// Finds and changes URLs on the clipboard for the jobs of this application.
//
// A job that moves or deletes many files reports them one by one. Reading the clipboard, looking
// for the URL in a list and writing the clipboard back for each of them takes minutes with tens of
// thousands of URLs on the clipboard, and every other clipboard user reads the new content each
// time. So the clipboard is read once per content, URLs are found with a hash, and once the
// clipboard holds our UrlsMimeData further changes are made in place. The other clipboard users
// are told about those changes at most every AnnounceInterval.
class ClipboardUrlsTracker : public QObject
{
    Q_OBJECT
public:
    static ClipboardUrlsTracker *self()
    {
        static QPointer<ClipboardUrlsTracker> s_self;
        if (!s_self) {
            s_self = new ClipboardUrlsTracker(QCoreApplication::instance());
        }
        return s_self;
    }

    // The URLs of the clipboard, or nullptr if it has none
    ClipboardUrls *urls()
    {
        const QMimeData *mimeData = QGuiApplication::clipboard()->mimeData();
        if (!mimeData) {
            reset();
            return nullptr;
        }
        if (!m_urls || mimeData != m_source) {
            m_ownMimeData = nullptr;
            m_announceTimer.stop();
            m_source = mimeData;
            m_urls = std::make_shared<ClipboardUrls>(KUrlMimeData::urlsFromMimeData(mimeData));
        }
        return m_urls->positions.isEmpty() ? nullptr : m_urls.get();
    }

    // To be called after changing urls()
    void urlsChanged()
    {
        QClipboard *clipboard = QGuiApplication::clipboard();
        if (m_ownMimeData && clipboard->mimeData() == m_ownMimeData) {
            m_ownMimeData->urlsChanged();
            if (!m_announceTimer.isActive()) {
                m_announceTimer.start();
            }
        } else {
            setClipboard();
        }
    }

private:
    static constexpr int AnnounceInterval = 200; // ms

    explicit ClipboardUrlsTracker(QObject *parent)
        : QObject(parent)
    {
        m_announceTimer.setSingleShot(true);
        m_announceTimer.setInterval(AnnounceInterval);
        connect(&m_announceTimer, &QTimer::timeout, this, &ClipboardUrlsTracker::announce);
        connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &ClipboardUrlsTracker::slotClipboardChanged);
    }

    void setClipboard()
    {
        auto mimeData = new UrlsMimeData(m_urls);
        m_ownMimeData = mimeData;
        m_source = mimeData;
        QClipboard *clipboard = QGuiApplication::clipboard();
        clipboard->setMimeData(mimeData); // takes ownership, calls slotClipboardChanged()
        if (clipboard->mimeData() != mimeData) {
            // The clipboard didn't take it
            reset();
        }
    }

    void announce()
    {
        if (m_ownMimeData && QGuiApplication::clipboard()->mimeData() == m_ownMimeData) {
            setClipboard();
        }
    }

    void slotClipboardChanged()
    {
        if (!m_ownMimeData || QGuiApplication::clipboard()->mimeData() != m_ownMimeData) {
            reset();
        }
    }

    void reset()
    {
        m_announceTimer.stop();
        m_ownMimeData = nullptr;
        m_source = nullptr;
        m_urls.reset();
    }

    std::shared_ptr<ClipboardUrls> m_urls;
    // What m_urls was read from. Only compared, never dereferenced.
    const QMimeData *m_source = nullptr;
    // Set while the clipboard has our own, changeable content
    UrlsMimeData *m_ownMimeData = nullptr;
    QTimer m_announceTimer;
};
}

static void updateUrlsInClipboard(KJob *job, const QHash<QUrl, QUrl> &movedUrls)
{
    CopyJob *copyJob = qobject_cast<CopyJob *>(job);
    FileCopyJob *fileCopyJob = qobject_cast<FileCopyJob *>(job);

    if (!copyJob && !fileCopyJob) {
        return;
    }

    ClipboardUrlsTracker *tracker = ClipboardUrlsTracker::self();
    ClipboardUrls *clipboardUrls = tracker->urls();
    if (!clipboardUrls) {
        return;
    }

    QHash<QUrl, QUrl> newUrls = movedUrls;
    if (copyJob && !copyJob->error()) {
        const QList<QUrl> urls = copyJob->srcUrls();
        const QUrl destUrl = copyJob->destUrl().adjusted(QUrl::StripTrailingSlash);
        for (const QUrl &url : urls) {
            if (!movedUrls.contains(url) && clipboardUrls->positions.contains(url)) {
                QUrl dUrl = destUrl;
                dUrl.setPath(Utils::concatPaths(dUrl.path(), url.fileName()));
                newUrls.insert(url, dUrl);
            }
        }
    } else if (fileCopyJob && !fileCopyJob->error()) {
        newUrls.insert(fileCopyJob->srcUrl(), fileCopyJob->destUrl());
    }

    if (clipboardUrls->replace(newUrls)) {
        tracker->urlsChanged();
    }
}

static void removeUrlsFromClipboard(KJob *job)
{
    SimpleJob *simpleJob = qobject_cast<SimpleJob *>(job);
    DeleteJob *deleteJob = qobject_cast<DeleteJob *>(job);

    if (!simpleJob && !deleteJob) {
        return;
    }

    QList<QUrl> deletedUrls;
    if (simpleJob) {
        deletedUrls << simpleJob->url();
    } else if (deleteJob) {
        deletedUrls << deleteJob->urls();
    }

    if (deletedUrls.isEmpty()) {
        return;
    }

    ClipboardUrlsTracker *tracker = ClipboardUrlsTracker::self();
    ClipboardUrls *clipboardUrls = tracker->urls();
    if (!clipboardUrls) {
        return;
    }

    bool removed = false;
    for (const QUrl &url : std::as_const(deletedUrls)) {
        removed |= clipboardUrls->remove(url);
    }

    if (removed) {
        tracker->urlsChanged();
    }
}

void ClipboardUpdater::slotResult(KJob *job)
{
    // What a failed or cancelled CopyJob did move is no longer at its old place
    if (job->error() && (m_mode != JobUiDelegateExtension::UpdateContent || m_movedUrls.isEmpty())) {
        return;
    }

    switch (m_mode) {
    case JobUiDelegateExtension::UpdateContent:
        updateUrlsInClipboard(job, m_movedUrls);
        break;
    case JobUiDelegateExtension::OverwriteContent:
        overwriteUrlsInClipboard(job);
        break;
    case JobUiDelegateExtension::RemoveContent:
        removeUrlsFromClipboard(job);
        break;
    }
}

void ClipboardUpdater::setMode(JobUiDelegateExtension::ClipboardUpdaterMode mode)
{
    m_mode = mode;
}

void ClipboardUpdater::update(const QUrl &srcUrl, const QUrl &destUrl)
{
    ClipboardUrlsTracker *tracker = ClipboardUrlsTracker::self();
    ClipboardUrls *clipboardUrls = tracker->urls();
    if (clipboardUrls && clipboardUrls->replace(QHash<QUrl, QUrl>{{srcUrl, destUrl}})) {
        tracker->urlsChanged();
    }
}

ClipboardUpdater::ClipboardUpdater(Job *job, JobUiDelegateExtension::ClipboardUpdaterMode mode)
    : QObject(job)
    , m_mode(mode)
{
    Q_ASSERT(job);
    connect(job, &KJob::result, this, &ClipboardUpdater::slotResult);
    if (auto copyJob = qobject_cast<CopyJob *>(job)) {
        connect(copyJob, &CopyJob::copyingDone, this, [this](KIO::Job *, const QUrl &from, const QUrl &to) {
            m_movedUrls.insert(from, to);
        });
    }
}

#include "clipboardupdater.moc"
#include "moc_clipboardupdater_p.cpp"
