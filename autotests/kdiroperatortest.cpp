/*
    This file is part of the KDE libraries
    SPDX-FileCopyrightText: 2009 David Faure <faure@kde.org>

    SPDX-License-Identifier: LGPL-2.0-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <KConfigGroup>
#include <KDirLister>
#include <KSharedConfig>
#include <QDir>
#include <QContextMenuEvent>
#include <QHeaderView>
#include <QMenu>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeView>
#include <kdiroperator.h>

/*!
 * Unit test for KDirOperator
 */
class KDirOperatorTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
    }

    void cleanupTestCase()
    {
    }

    void testNoViewConfig()
    {
        KDirOperator dirOp;

        // setIconsZoom/setIconSize try to write config.
        // Make sure it won't crash if setViewConfig() isn't called.

        // Now the same for setIconSize
        dirOp.setIconSize(50);
        QCOMPARE(dirOp.iconSize(), 50);
    }

    void testReadConfig()
    {
        // Test: Make sure readConfig() and then setViewMode() restores
        // the correct kind of view.
        KDirOperator *dirOp = new KDirOperator;
        dirOp->setViewMode(KFile::DetailTree);
        dirOp->setShowHiddenFiles(true);
        KConfigGroup cg(KSharedConfig::openConfig(), QStringLiteral("diroperator"));
        dirOp->writeConfig(cg);
        delete dirOp;

        dirOp = new KDirOperator;
        dirOp->readConfig(cg);
        dirOp->setViewMode(KFile::Default);
        QVERIFY(dirOp->showHiddenFiles());
        // KDirOperatorDetail inherits QTreeView, so this test should work
        QVERIFY(qobject_cast<QTreeView *>(dirOp->view()));
        delete dirOp;
    }

    /*!
     * testBug187066 does the following:
     *
     * 1. Open a KDirOperator in kdelibs/kfile
     * 2. Set the current item to "file:///"
     * 3. Set the current item to "file:///.../kdelibs/kfile/tests/kdiroperatortest.cpp"
     *
     * This may result in a crash, see https://bugs.kde.org/show_bug.cgi?id=187066
     */

    void testBug187066()
    {
        const QString dir = QFileInfo(QFINDTESTDATA("kdiroperatortest.cpp")).absolutePath();
        const QUrl kFileDirUrl(QUrl::fromLocalFile(dir).adjusted(QUrl::RemoveFilename));

        KDirOperator dirOp(kFileDirUrl);
        QSignalSpy completedSpy(dirOp.dirLister(), qOverload<>(&KCoreDirLister::completed));
        dirOp.setViewMode(KFile::DetailTree);
        completedSpy.wait(1000);
        dirOp.setCurrentItem(QUrl(QStringLiteral("file:///")));
        dirOp.setCurrentItem(QUrl::fromLocalFile(QFINDTESTDATA("kdiroperatortest.cpp")));
        // completedSpy.wait(1000);
        QTest::qWait(1000);
    }

    void testSetUrlPathAdjustment_data()
    {
        QTest::addColumn<QUrl>("url");
        QTest::addColumn<QUrl>("expectedUrl");

        QTest::newRow("with_host") << QUrl(QStringLiteral("ftp://foo.com/folder")) << QUrl(QStringLiteral("ftp://foo.com/folder/"));
        QTest::newRow("with_no_host") << QUrl(QStringLiteral("smb://")) << QUrl(QStringLiteral("smb://"));
        QTest::newRow("with_host_without_path") << QUrl(QStringLiteral("ftp://user@example.com")) << QUrl(QStringLiteral("ftp://user@example.com"));
        QTest::newRow("with_trailing_slashs") << QUrl::fromLocalFile(QDir::tempPath() + QLatin1String("////////"))
                                              << QUrl::fromLocalFile(QDir::tempPath() + QLatin1Char('/'));
    }

    void testSetUrlPathAdjustment()
    {
        QFETCH(QUrl, url);
        QFETCH(QUrl, expectedUrl);

        KDirOperator dirOp;
        QSignalSpy spy(&dirOp, &KDirOperator::urlEntered);
        dirOp.setUrl(url, true);
        QCOMPARE(spy.takeFirst().at(0).toUrl(), expectedUrl);
    }

    void testSupportedSchemes()
    {
        KDirOperator dirOp;
        QSignalSpy spy(&dirOp, &KDirOperator::urlEntered);
        QCOMPARE(dirOp.supportedSchemes(), QStringList());
        dirOp.setSupportedSchemes({"file"});
        QCOMPARE(dirOp.supportedSchemes(), QStringList("file"));
        dirOp.setUrl(QUrl("smb://foo/bar"), true);
        QCOMPARE(spy.count(), 0);
        const auto fileUrl = QUrl::fromLocalFile(QDir::homePath() + QLatin1Char('/'));
        dirOp.setUrl(fileUrl, true);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toUrl(), fileUrl);
    }

    void testEnabledDirHighlighting()
    {
        const QString path = QFileInfo(QFINDTESTDATA("kdiroperatortest.cpp")).absolutePath() + QLatin1Char('/');
        // <src dir>/autotests/
        const QUrl dirC = QUrl::fromLocalFile(path);
        const QUrl dirB = dirC.resolved(QUrl(QStringLiteral("..")));
        const QUrl dirA = dirB.resolved(QUrl(QStringLiteral("..")));

        KDirOperator dirOp(dirC);

        dirOp.show();
        dirOp.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dirOp));

        dirOp.setViewMode(KFile::Default);

        // first case, go up...
        dirOp.cdUp();
        QCOMPARE(dirOp.url(), dirB);

        // the selection will happen after the dirLister has completed listing
        QTRY_VERIFY(!dirOp.selectedItems().isEmpty());
        QCOMPARE(dirOp.selectedItems().at(0).url(), dirC.adjusted(QUrl::StripTrailingSlash));

        // same as above
        dirOp.cdUp();
        QCOMPARE(dirOp.url(), dirA);

        QTRY_VERIFY(!dirOp.selectedItems().isEmpty());
        QCOMPARE(dirOp.selectedItems().at(0).url(), dirB.adjusted(QUrl::StripTrailingSlash));

        // we were in A/B/C, went up twice, now in A/
        // going back, we are in B/ and C/ is highlighted
        dirOp.back();
        QCOMPARE(dirOp.url(), dirB);

        QTRY_VERIFY(!dirOp.selectedItems().isEmpty());
        QCOMPARE(dirOp.selectedItems().at(0).url(), dirC.adjusted(QUrl::StripTrailingSlash));

        dirOp.clearHistory();
        // we start in A/
        dirOp.setUrl(dirA, true);
        QCOMPARE(dirOp.url(), dirA);
        // go to B/
        dirOp.setUrl(dirB, true);
        QCOMPARE(dirOp.url(), dirB);
        // go to C/
        dirOp.setUrl(dirC, true);
        QCOMPARE(dirOp.url(), dirC);

        // go back, C/ is highlighted
        dirOp.back();
        QCOMPARE(dirOp.url(), dirB);

        QTRY_VERIFY(!dirOp.selectedItems().isEmpty());
        QCOMPARE(dirOp.selectedItems().at(0).url(), dirC.adjusted(QUrl::StripTrailingSlash));

        // go back, B/ is highlighted
        dirOp.back();
        QCOMPARE(dirOp.url(), dirA);

        QTRY_VERIFY(!dirOp.selectedItems().isEmpty());
        QCOMPARE(dirOp.selectedItems().at(0).url(), dirB.adjusted(QUrl::StripTrailingSlash));
    }

    void testDisabledDirHighlighting()
    {
        const QString path = QFileInfo(QFINDTESTDATA("kdiroperatortest.cpp")).absolutePath() + QLatin1Char('/');
        // <src dir>/autotests/
        const QUrl dirC = QUrl::fromLocalFile(path);
        const QUrl dirB = dirC.resolved(QUrl(QStringLiteral("..")));
        const QUrl dirA = dirB.resolved(QUrl(QStringLiteral("..")));

        KDirOperator dirOp(dirC);
        dirOp.setEnableDirHighlighting(false);

        dirOp.show();
        dirOp.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dirOp));

        dirOp.setViewMode(KFile::Default);

        // finishedLoading is emitted when the dirLister emits the completed signal
        QSignalSpy finishedSpy(&dirOp, &KDirOperator::finishedLoading);
        // first case, go up...
        dirOp.cdUp();
        QCOMPARE(dirOp.url(), dirB);

        QVERIFY(finishedSpy.wait(1000));
        // ... no items highlighted
        QVERIFY(dirOp.selectedItems().isEmpty());

        // same as above
        dirOp.cdUp();
        QCOMPARE(dirOp.url(), dirA);

        QVERIFY(finishedSpy.wait(1000));
        QVERIFY(dirOp.selectedItems().isEmpty());

        // we were in A/B/C, went up twice, now in A/
        dirOp.back();
        QCOMPARE(dirOp.url(), dirB);

        QVERIFY(finishedSpy.wait(1000));
        QVERIFY(dirOp.selectedItems().isEmpty());

        dirOp.clearHistory();
        // we start in A/
        dirOp.setUrl(dirA, true);
        QCOMPARE(dirOp.url(), dirA);
        // go to B/
        dirOp.setUrl(dirB, true);
        QCOMPARE(dirOp.url(), dirB);
        // go to C/
        dirOp.setUrl(dirC, true);
        QCOMPARE(dirOp.url(), dirC);

        dirOp.back();
        QCOMPARE(dirOp.url(), dirB);

        QVERIFY(finishedSpy.wait(1000));
        QVERIFY(dirOp.selectedItems().isEmpty());

        dirOp.back();
        QCOMPARE(dirOp.url(), dirA);

        QVERIFY(finishedSpy.wait(1000));
        QVERIFY(dirOp.selectedItems().isEmpty());
    }

    /*!
     * If one copies the location of a file and then paste that into the location bar,
     * the directory browser should show the directory of the file instead of showing an error.
     * \sa https://bugs.kde.org/459900
     */
    void testDetailViewSidePadding_data()
    {
        QTest::addColumn<KFile::FileView>("viewMode");
        QTest::newRow("detail") << KFile::Detail;
        QTest::newRow("detailtree") << KFile::DetailTree;
    }

    // Like in Dolphin, the ends of each row are background, so there is always space to click
    void testDetailViewSidePadding()
    {
        QFETCH(KFile::FileView, viewMode);

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        for (const QString &name : {QStringLiteral("a.txt"), QStringLiteral("b.txt")}) {
            QFile file(tempDir.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QVERIFY(QDir(tempDir.path()).mkdir(QStringLiteral("sub")));
        QFile subFile(tempDir.filePath(QStringLiteral("sub/c.txt")));
        QVERIFY(subFile.open(QIODevice::WriteOnly));
        const QUrl dirUrl = QUrl::fromLocalFile(tempDir.path());

        KDirOperator dirOp(dirUrl);
        dirOp.resize(600, 400);
        dirOp.show();
        dirOp.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dirOp));
        dirOp.setViewMode(viewMode);

        auto *view = qobject_cast<QTreeView *>(dirOp.view());
        QVERIFY(view);
        QTRY_COMPARE(view->model()->rowCount(), 3);

        auto rowOf = [view](const QString &name) {
            const QModelIndexList matches = view->model()->match(view->model()->index(0, 0), Qt::DisplayRole, name, 1, Qt::MatchExactly);
            return matches.isEmpty() ? QModelIndex() : matches.first();
        };
        const QModelIndex fileIndex = rowOf(QStringLiteral("a.txt"));
        const QModelIndex dirIndex = rowOf(QStringLiteral("sub"));
        QVERIFY(fileIndex.isValid());
        QVERIFY(dirIndex.isValid());

        const int rowLeft = view->columnViewportPosition(0);
        const int rowRight = rowLeft + view->header()->length();
        const int padding = view->indentation();
        const int fileY = view->visualRect(fileIndex).center().y();
        const QPoint leadingPadding(rowLeft + padding / 2, fileY);
        const QPoint trailingPadding(rowRight - padding / 2, fileY);
        const QPoint content(rowLeft + padding + 30, fileY);

        QCOMPARE(view->indexAt(content).siblingAtColumn(0), fileIndex);
        QVERIFY(!view->indexAt(leadingPadding).isValid());
        QVERIFY(!view->indexAt(trailingPadding).isValid());

        // A click in either padding deselects
        for (const QPoint &pos : {leadingPadding, trailingPadding}) {
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, content);
            QCOMPARE(dirOp.selectedItems().size(), 1);
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, pos);
            QVERIFY(dirOp.selectedItems().isEmpty());
        }

        // The context menu there is the one of the current folder, like for empty space
        KFileItem menuItem;
        connect(&dirOp, &KDirOperator::contextMenuAboutToShow, this, [&menuItem](const KFileItem &item, QMenu *menu) {
            menuItem = item;
            QTimer::singleShot(0, menu, &QMenu::close);
        });
        auto openContextMenu = [view](const QPoint &pos) {
            QContextMenuEvent event(QContextMenuEvent::Mouse, pos, view->viewport()->mapToGlobal(pos));
            QCoreApplication::sendEvent(view->viewport(), &event);
        };
        openContextMenu(content);
        QCOMPARE(menuItem.name(), QStringLiteral("a.txt"));
        for (const QPoint &pos : {leadingPadding, trailingPadding}) {
            menuItem = KFileItem();
            openContextMenu(pos);
            QCOMPARE(menuItem.url().adjusted(QUrl::StripTrailingSlash), dirUrl.adjusted(QUrl::StripTrailingSlash));
        }

        // In the tree view, the top-level expanders in the leading padding still work, without deselecting
        const QPoint dirExpander(rowLeft + padding / 2, view->visualRect(dirIndex).center().y());
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, content);
        QTest::mouseClick(view->viewport(), Qt::RightButton, {}, dirExpander);
        QVERIFY(!view->isExpanded(dirIndex));
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, content);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, dirExpander);
        if (viewMode == KFile::DetailTree) {
            QVERIFY(view->isExpanded(dirIndex));
            QCOMPARE(dirOp.selectedItems().size(), 1);
        } else {
            QVERIFY(!view->isExpanded(dirIndex));
            QVERIFY(dirOp.selectedItems().isEmpty());
        }
    }

    void test_bug459900()
    {
        KDirOperator dirOp;
        QSignalSpy urlEnteredSpy(&dirOp, &KDirOperator::urlEntered);
        // Try to open a file
        const QString filePath = QFINDTESTDATA("servicemenu_protocol_mime_test_data/kio/servicemenus/mimetype_dir.desktop");
        dirOp.setUrl(QUrl::fromLocalFile(filePath), true);
        // Should accept the file and use its parent directory
        QCOMPARE(urlEnteredSpy.size(), 1);
        const QUrl fileUrl = QUrl::fromLocalFile(QFileInfo(filePath).absolutePath());
        QCOMPARE(urlEnteredSpy.takeFirst().at(0).toUrl().adjusted(QUrl::StripTrailingSlash), fileUrl);
        // Even in the same directory, KDirOperator should update the text in pathCombo
        dirOp.setUrl(QUrl::fromLocalFile(filePath), true);
        QCOMPARE(urlEnteredSpy.size(), 1);
        QCOMPARE(urlEnteredSpy.takeFirst().at(0).toUrl().adjusted(QUrl::StripTrailingSlash), fileUrl.adjusted(QUrl::StripTrailingSlash));
    }

    void testRedirectedUrlPathAdjustment()
    {
        KDirOperator dirOp;
        QSignalSpy urlEnteredSpy(&dirOp, &KDirOperator::urlEntered);

        const QUrl oldUrl(QStringLiteral("sftp://dev/"));
        const QUrl redirectedUrl(QStringLiteral("sftp://dev/home/ian"));
        const QUrl expectedUrl(QStringLiteral("sftp://dev/home/ian/"));

        Q_EMIT dirOp.dirLister()->redirection(oldUrl, redirectedUrl);

        QCOMPARE(dirOp.url(), expectedUrl);
        QCOMPARE(urlEnteredSpy.size(), 1);
        QCOMPARE(urlEnteredSpy.takeFirst().at(0).toUrl(), expectedUrl);
    }
};

QTEST_MAIN(KDirOperatorTest)

#include "kdiroperatortest.moc"
