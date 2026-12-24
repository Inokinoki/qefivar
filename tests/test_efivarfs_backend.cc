#include <QtTest/QtTest>
#include <QFile>
#include <QTemporaryDir>

#include <signal.h>
#include <sys/resource.h>

#include "../qefi.h"

// Make every write() to a regular file fail, while open() and unlink() work
class FailingWrites
{
public:
    FailingWrites()
    {
        m_handler = signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &m_limit);
        struct rlimit none = m_limit;
        none.rlim_cur = 0;
        setrlimit(RLIMIT_FSIZE, &none);
    }
    ~FailingWrites()
    {
        setrlimit(RLIMIT_FSIZE, &m_limit);
        signal(SIGXFSZ, m_handler);
    }
private:
    struct rlimit m_limit;
    sighandler_t m_handler;
};

// Run the Linux backend on a temporary directory instead of the real efivarfs
class TestEfivarfsBackend : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void test_create();
    void test_overwrite_with_shorter_value();
    void test_overwrite_keeps_attributes();
    void test_failed_overwrite_keeps_old_value();
    void test_failed_create_leaves_nothing();
    void test_empty_value_deletes();
    void test_missing_store();
private:
    QString path() const { return m_dir.path() + QStringLiteral("/store/BootOrder-") + m_guid.toString(QUuid::WithoutBraces); }
    QByteArray raw() const
    {
        QFile file(path());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    QTemporaryDir m_dir;
    const QUuid m_guid = QUuid(QStringLiteral("8be4df61-93ca-11d2-aa0d-00e098032b8c"));
    const QString m_name = QStringLiteral("BootOrder");
    const QByteArray m_old = QByteArray::fromHex("01000a000200");
    const QByteArray m_attributes = QByteArray::fromHex("07000000");
};

void TestEfivarfsBackend::initTestCase()
{
    QVERIFY(m_dir.isValid());
    // The backend caches the path on its first use
    qputenv("EFIVARFS_PATH", QFile::encodeName(m_dir.path() + QStringLiteral("/store/")));
}

void TestEfivarfsBackend::init()
{
    QDir store(m_dir.path() + QStringLiteral("/store"));
    store.removeRecursively();
    QVERIFY(QDir(m_dir.path()).mkdir(QStringLiteral("store")));
}

void TestEfivarfsBackend::test_create()
{
    QVERIFY(qefi_set_variable(m_guid, m_name, m_old));
    QCOMPARE(raw(), m_attributes + m_old);
    QCOMPARE(qefi_get_variable(m_guid, m_name), m_old);
}

void TestEfivarfsBackend::test_overwrite_with_shorter_value()
{
    QVERIFY(qefi_set_variable(m_guid, m_name, m_old));
    QVERIFY(qefi_set_variable_uint16(m_guid, m_name, 0x000a));
    QCOMPARE(raw(), m_attributes + QByteArray::fromHex("0a00"));
}

void TestEfivarfsBackend::test_overwrite_keeps_attributes()
{
    const QByteArray attributes = QByteArray::fromHex("03000000");
    QFile file(path());
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(attributes + m_old);
    file.close();

    QVERIFY(qefi_set_variable(m_guid, m_name, QByteArray::fromHex("0a00")));
    QCOMPARE(raw(), attributes + QByteArray::fromHex("0a00"));
}

void TestEfivarfsBackend::test_failed_overwrite_keeps_old_value()
{
    QVERIFY(qefi_set_variable(m_guid, m_name, m_old));
    bool written;
    {
        FailingWrites failing;
        written = qefi_set_variable(m_guid, m_name, QByteArray::fromHex("0a00"));
    }
    QVERIFY(!written);
    QCOMPARE(raw(), m_attributes + m_old);
}

void TestEfivarfsBackend::test_failed_create_leaves_nothing()
{
    bool written, written16;
    {
        FailingWrites failing;
        written = qefi_set_variable(m_guid, m_name, m_old);
        written16 = qefi_set_variable_uint16(m_guid, m_name, 1);
    }
    QVERIFY(!written);
    QVERIFY(!written16);
    QVERIFY(!QFile::exists(path()));
}

void TestEfivarfsBackend::test_empty_value_deletes()
{
    QVERIFY(qefi_set_variable(m_guid, m_name, m_old));
    QVERIFY(qefi_set_variable(m_guid, m_name, QByteArray()));
    QVERIFY(!QFile::exists(path()));
    // Already deleted
    QVERIFY(qefi_set_variable(m_guid, m_name, QByteArray()));
}

void TestEfivarfsBackend::test_missing_store()
{
    QVERIFY(QDir(m_dir.path() + QStringLiteral("/store")).removeRecursively());
    QVERIFY(!qefi_set_variable(m_guid, m_name, m_old));
    QVERIFY(!qefi_set_variable_uint16(m_guid, m_name, 1));
}

QTEST_GUILESS_MAIN(TestEfivarfsBackend)

#include "test_efivarfs_backend.moc"
