/*
    This file is part of KDE
    SPDX-FileCopyrightText: 2013 Dawit Alemayehu <adawit@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "clipboardupdatertest.h"

#include <QtTestWidgets>

#include "kiotesthelper.h"
#include <kio/copyjob.h>
#include <kio/deletejob.h>
#include <kio/filecopyjob.h>
#include <kio/paste.h>
#include <kio/pastejob.h>
#include <kio/simplejob.h>

#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QMimeData>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <algorithm>

QTEST_MAIN(ClipboardUpdaterTest)

using namespace KIO;

static QList<QUrl> tempFiles(const QTemporaryDir &dir, const QString &baseName, int count = 3)
{
    QList<QUrl> urls;
    const QString path = dir.path();
    for (int i = 1; i < count + 1; ++i) {
        const QString file = (path + '/' + baseName + QString::number(i));
        urls << QUrl::fromLocalFile(file);
        createTestFile(file);
    }
    return urls;
}

void ClipboardUpdaterTest::testPasteAfterRenameFiles()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("rfile"));

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    for (const QUrl &url : urls) {
        QUrl newUrl = url;
        newUrl.setPath(url.path() + QLatin1String("_renamed"));
        KIO::SimpleJob *job = KIO::rename(url, newUrl, KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
    }

    const QString pasteDir = dir.path() + QLatin1String("/pastedir");
    createTestDirectory(pasteDir, NoSymlink);
    KIO::Job *job = KIO::paste(clipboard->mimeData(), QUrl::fromLocalFile(pasteDir));
    QVERIFY2(job->exec(), qPrintable(job->errorString()));
    QCOMPARE(job->error(), 0);
}

void ClipboardUpdaterTest::testPasteAfterMoveFile()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("mfile"), 1);

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    const QString moveDir = dir.path() + QLatin1String("/movedir/");
    createTestDirectory(moveDir, NoSymlink);
    const QUrl srcUrl = urls.first();
    QUrl destUrl = QUrl::fromLocalFile(moveDir);
    destUrl = destUrl.adjusted(QUrl::RemoveFilename);
    destUrl.setPath(destUrl.path() + srcUrl.fileName());
    KIO::FileCopyJob *mJob = KIO::file_move(srcUrl, destUrl, -1, KIO::HideProgressInfo);
    QVERIFY(mJob->exec());

    const QString pasteDir = dir.path() + QLatin1String("/pastedir");
    createTestDirectory(pasteDir, NoSymlink);
    KIO::Job *job = KIO::paste(clipboard->mimeData(), QUrl::fromLocalFile(pasteDir));
    QVERIFY2(job->exec(), qPrintable(job->errorString()));
    QCOMPARE(job->error(), 0);
}

void ClipboardUpdaterTest::testPasteAfterMoveFiles()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("mfile"));

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    const QString moveDir = dir.path() + QLatin1String("/movedir");
    createTestDirectory(moveDir, NoSymlink);
    KIO::CopyJob *mJob = KIO::move(urls, QUrl::fromLocalFile(moveDir), KIO::HideProgressInfo);
    QVERIFY(mJob->exec());

    const QString pasteDir = dir.path() + QLatin1String("/pastedir");
    createTestDirectory(pasteDir, NoSymlink);
    KIO::Job *job = KIO::paste(clipboard->mimeData(), QUrl::fromLocalFile(pasteDir));
    QVERIFY2(job->exec(), qPrintable(job->errorString()));
    QCOMPARE(job->error(), 0);
}

void ClipboardUpdaterTest::testMoveFilesUpdatesClipboardOnce()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("mfile"));

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);
    QSignalSpy spy(clipboard, &QClipboard::dataChanged);

    const QString moveDir = dir.path() + QLatin1String("/movedir");
    createTestDirectory(moveDir, NoSymlink);
    KIO::CopyJob *mJob = KIO::move(urls, QUrl::fromLocalFile(moveDir), KIO::HideProgressInfo);
    QVERIFY(mJob->exec());

    // Bug 469753: the clipboard used to be rewritten once per moved file
    QCOMPARE(spy.count(), 1);
    QList<QUrl> movedUrls;
    for (const QUrl &url : urls) {
        movedUrls << QUrl::fromLocalFile(moveDir + QLatin1Char('/') + url.fileName());
    }
    QCOMPARE(clipboard->mimeData()->urls(), movedUrls);
}

void ClipboardUpdaterTest::testPasteAfterDeleteFile()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("dfile"), 1);

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    SimpleJob *sJob = KIO::file_delete(urls.first(), KIO::HideProgressInfo);
    QVERIFY(sJob->exec());

    QVERIFY(!clipboard->mimeData()->hasUrls());

    const QString pasteDir = dir.path() + QLatin1String("/pastedir");
    createTestDirectory(pasteDir, NoSymlink);
    KIO::Job *job = KIO::paste(clipboard->mimeData(), QUrl::fromLocalFile(pasteDir), KIO::DefaultFlags);
    QVERIFY(job);
    QVERIFY(job->exec());
    QCOMPARE(job->error(), 0);
}

void ClipboardUpdaterTest::testPasteAfterDeleteFiles()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("dfile"));

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    DeleteJob *dJob = KIO::del(urls, KIO::HideProgressInfo);
    QVERIFY(dJob->exec());

    QVERIFY(!clipboard->mimeData()->hasUrls());

    const QString pasteDir = dir.path() + QLatin1String("/pastedir");
    createTestDirectory(pasteDir, NoSymlink);
    KIO::Job *job = KIO::paste(clipboard->mimeData(), QUrl::fromLocalFile(pasteDir), KIO::DefaultFlags);
    QVERIFY(job);
    QVERIFY(job->exec());
    QCOMPARE(job->error(), 0);
}

// A job that handles many files must not take long, or lose track, when the clipboard has many URLs
void ClipboardUpdaterTest::testManyUrls()
{
    QTemporaryDir dir;
    const int fileCount = 300;
    const QList<QUrl> files = tempFiles(dir, QStringLiteral("file"), fileCount);

    // Files that exist, in between many URLs that no job touches. One file is there twice.
    QList<QUrl> urls;
    for (int i = 0; i < 20000; ++i) {
        urls << QUrl::fromLocalFile(QStringLiteral("/nonexistent/clipboardupdatertest/Screenshot %1.png").arg(i));
        if (i % 50 == 0 && i / 50 < fileCount) {
            urls << files.at(i / 50);
        }
    }
    urls << files.at(7);

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    QElapsedTimer timer;
    timer.start();

    // Rename the first 100, one job each
    QList<QUrl> expectedUrls = urls;
    for (int i = 0; i < 100; ++i) {
        QUrl newUrl = files.at(i);
        newUrl.setPath(newUrl.path() + QLatin1String("_renamed"));
        KIO::SimpleJob *job = KIO::rename(files.at(i), newUrl, KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
        std::ranges::replace(expectedUrls, files.at(i), newUrl);
        // The clipboard is right after every job
        if (i % 25 == 0) {
            QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);
        }
    }
    QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);

    // Move the next 100 with one job
    const QString moveDir = dir.path() + QLatin1String("/movedir");
    createTestDirectory(moveDir, NoSymlink);
    const QList<QUrl> toMove = files.mid(100, 100);
    KIO::CopyJob *moveJob = KIO::move(toMove, QUrl::fromLocalFile(moveDir), KIO::HideProgressInfo);
    QVERIFY2(moveJob->exec(), qPrintable(moveJob->errorString()));
    for (QUrl &url : expectedUrls) {
        if (toMove.contains(url)) {
            url = QUrl::fromLocalFile(moveDir + QLatin1Char('/') + url.fileName());
        }
    }
    QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);

    // Delete the last 100 with one job
    const QList<QUrl> toDelete = files.mid(200, 100);
    KIO::DeleteJob *deleteJob = KIO::del(toDelete, KIO::HideProgressInfo);
    QVERIFY2(deleteJob->exec(), qPrintable(deleteJob->errorString()));
    expectedUrls.removeIf([&toDelete](const QUrl &url) {
        return toDelete.contains(url);
    });
    QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);
    QCOMPARE(expectedUrls.size(), urls.size() - 100);

    // ... and one of the renamed ones, which is there twice, with a job of its own
    QUrl renamed = files.at(7);
    renamed.setPath(renamed.path() + QLatin1String("_renamed"));
    QCOMPARE(expectedUrls.count(renamed), 2);
    KIO::SimpleJob *fileDeleteJob = KIO::file_delete(renamed, KIO::HideProgressInfo);
    QVERIFY2(fileDeleteJob->exec(), qPrintable(fileDeleteJob->errorString()));
    expectedUrls.removeAll(renamed);
    QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);

    qDebug() << "300 files handled with" << urls.size() << "URLs on the clipboard in" << timer.elapsed() << "ms";
}

// Changing the clipboard content in place still tells the other users of the clipboard
void ClipboardUpdaterTest::testChangesAreAnnounced()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("afile"), 20);

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    QSignalSpy spy(clipboard, &QClipboard::dataChanged);
    QList<QUrl> expectedUrls;
    for (const QUrl &url : urls) {
        QUrl newUrl = url;
        newUrl.setPath(url.path() + QLatin1String("_renamed"));
        expectedUrls << newUrl;
        KIO::SimpleJob *job = KIO::rename(url, newUrl, KIO::HideProgressInfo);
        QVERIFY2(job->exec(), qPrintable(job->errorString()));
    }
    QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);
    // Told about the first change at once, and not about each of the others
    QVERIFY(spy.count() >= 1);
    QVERIFY(spy.count() < urls.size());

    // Told about the last change in the end
    spy.clear();
    QVERIFY(spy.wait(2000));
    QCOMPARE(clipboard->mimeData()->urls(), expectedUrls);
    QVERIFY(clipboard->mimeData()->hasUrls());
    QVERIFY(!spy.wait(500));
}

// What somebody else put on the clipboard in the meantime is not replaced by what was there before
void ClipboardUpdaterTest::testOtherClipboardContentIsLeftAlone()
{
    QTemporaryDir dir;
    const QList<QUrl> urls = tempFiles(dir, QStringLiteral("ofile"), 4);

    QClipboard *clipboard = QApplication::clipboard();
    QMimeData *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    clipboard->setMimeData(mimeData);

    auto renameFile = [&urls](int i) {
        QUrl newUrl = urls.at(i);
        newUrl.setPath(newUrl.path() + QLatin1String("_renamed"));
        KIO::SimpleJob *job = KIO::rename(urls.at(i), newUrl, KIO::HideProgressInfo);
        return job->exec();
    };

    // The clipboard has our changed content now
    QVERIFY(renameFile(0));
    QVERIFY(renameFile(1));
    QCOMPARE(clipboard->mimeData()->urls().size(), 4);

    // Text replaces it. Renaming a file that was on the clipboard before doesn't bring the URLs back.
    clipboard->setText(QStringLiteral("some text"));
    QVERIFY(renameFile(2));
    QVERIFY(!clipboard->mimeData()->hasUrls());
    QCOMPARE(clipboard->text(), QStringLiteral("some text"));
    QTest::qWait(500); // nothing is announced later either
    QVERIFY(!clipboard->mimeData()->hasUrls());
    QCOMPARE(clipboard->text(), QStringLiteral("some text"));

    // Other URLs replace it. Only they are looked at.
    const QList<QUrl> otherUrls{urls.at(3), QUrl::fromLocalFile(QStringLiteral("/nonexistent/other"))};
    mimeData = new QMimeData();
    mimeData->setUrls(otherUrls);
    clipboard->setMimeData(mimeData);
    QVERIFY(renameFile(3));
    QUrl renamed = urls.at(3);
    renamed.setPath(renamed.path() + QLatin1String("_renamed"));
    QCOMPARE(clipboard->mimeData()->urls(), (QList<QUrl>{renamed, otherUrls.at(1)}));
}

#include "moc_clipboardupdatertest.cpp"
