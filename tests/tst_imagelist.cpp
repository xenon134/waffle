#include "imagelist.h"

#include "support/test_env.h"

#include <QTemporaryDir>

// P0 scaffold: proves the seam + support code work. Full coverage lands in P1.
class TestImageList : public QObject
{
    Q_OBJECT

private slots:
    void emptyDirectory();
};

void TestImageList::emptyDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QCOMPARE(listImageFiles(dir.path()), QStringList());
}

WAFFLE_TEST_MAIN(TestImageList)
#include "tst_imagelist.moc"
