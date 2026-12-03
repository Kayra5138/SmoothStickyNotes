#include "mdline.h"

#include <QRandomGenerator>
#include <QTest>

using namespace Md;

namespace {

Span span(const QString &text, int formats = 0)
{
    Span s;
    s.text = text;
    s.formats = formats;
    return s;
}

Span link(const QString &text, Link kind, const QString &href, int formats = 0)
{
    Span s = span(text, formats);
    s.link = kind;
    s.href = href;
    return s;
}

QString describe(const QList<Span> &spans)
{
    QStringList parts;
    for (const Span &s : spans)
        parts << QStringLiteral("[%1|f%2|l%3:%4%5]").arg(s.text).arg(s.formats).arg(int(s.link)).arg(s.href, s.verbatim ? QStringLiteral("|v") : QString());
    return parts.join(u' ');
}

Line paragraph(const QList<Span> &spans)
{
    Line l;
    l.spans = spans;
    return l;
}

} // namespace

class TestMdLine : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void structure()
    {
        const QList<Line> l = parse(QStringLiteral(
            "# Title\n"          // 0
            "## Sub ##\n"        // 1
            "- [ ] open\n"       // 2
            "- [x] done\n"       // 3
            "\t- [/] half\n"     // 4
            "* star\n"           // 5
            "3) third\n"         // 6
            "> quoted\n"         // 7
            "> - [ ] in quote\n" // 8
            "![[photo.png|300]]\n" // 9
            "![[Other note]]\n"  // 10
            "```js\n"            // 11
            "- [ ] not a task\n" // 12
            "```\n"              // 13
            "| a | b |\n"        // 14
            "---\n"              // 15
            "plain\r"));         // 16
        QCOMPARE(l.size(), 17);
        QCOMPARE(l[0].kind, Kind::Heading);
        QCOMPARE(l[0].level, 1);
        QCOMPARE(l[0].visibleText(), QStringLiteral("Title"));
        QCOMPARE(l[1].visibleText(), QStringLiteral("Sub"));
        QCOMPARE(l[2].kind, Kind::Task);
        QVERIFY(!l[2].checked);
        QVERIFY(l[3].checked);
        QCOMPARE(l[4].indent, 1);
        QCOMPARE(l[4].checkChar, QChar(u'/'));
        QVERIFY(l[4].checked);
        QCOMPARE(l[5].kind, Kind::Bullet);
        QCOMPARE(l[5].marker, QStringLiteral("*"));
        QCOMPARE(l[6].kind, Kind::Ordered);
        QCOMPARE(l[6].marker, QStringLiteral("3)"));
        QCOMPARE(l[7].kind, Kind::Paragraph);
        QCOMPARE(l[7].quoteDepth(), 1);
        QCOMPARE(l[8].kind, Kind::Task);
        QVERIFY(l[8].isQuote());
        QCOMPARE(l[9].kind, Kind::Embed);
        QCOMPARE(l[9].embedTarget, QStringLiteral("photo.png"));
        QCOMPARE(l[9].embedSize, QStringLiteral("300"));
        QCOMPARE(l[10].kind, Kind::Paragraph); // a note embed: shown as a link
        QCOMPARE(l[10].spans.first().link, Link::Embed);
        for (int i : {11, 12, 13, 14, 15})
            QCOMPARE(l[i].kind, Kind::Raw);
        QCOMPARE(l[12].visibleText(), QStringLiteral("- [ ] not a task"));
        QCOMPARE(l[16].raw, QStringLiteral("plain\r"));
        QCOMPARE(l[16].visibleText(), QStringLiteral("plain"));
    }

    void indentation()
    {
        QList<Line> l = parse(QStringLiteral("- a\n  - b\n    - c"));
        QCOMPARE(l[1].indent, 1);
        QCOMPARE(l[2].indent, 2);
        l = parse(QStringLiteral("- a\n    - b\n\t- c"));
        QCOMPARE(l[1].indent, 1);
        QCOMPARE(l[2].indent, 1);
        // a code block needs a blank line before it, and no list around
        l = parse(QStringLiteral("- a\n\n    still the list"));
        QCOMPARE(l[2].kind, Kind::Paragraph);
        l = parse(QStringLiteral("text\n\n    code"));
        QCOMPARE(l[2].kind, Kind::Raw);
    }

    void inlineLooks_data()
    {
        QTest::addColumn<QString>("md");
        QTest::addColumn<QString>("expected");
        QTest::newRow("bold") << "a **b** c" << "[a |f0|l0:] [b|f1|l0:] [ c|f0|l0:]";
        QTest::newRow("italic") << "*a* _b_" << "[a|f2|l0:] [ |f0|l0:] [b|f2|l0:]";
        QTest::newRow("bold italic") << "***a***" << "[a|f3|l0:]";
        QTest::newRow("nested") << "**a *b* c**" << "[a |f1|l0:] [b|f3|l0:] [ c|f1|l0:]";
        QTest::newRow("strike highlight") << "~~a~~ ==b==" << "[a|f4|l0:] [ |f0|l0:] [b|f16|l0:]";
        QTest::newRow("single tilde") << "~a~" << "[~a~|f0|l0:]";
        QTest::newRow("code") << "x `a*b*` y" << "[x |f0|l0:] [a*b*|f8|l0:] [ y|f0|l0:]";
        QTest::newRow("code backticks") << "``a`b``" << "[a`b|f8|l0:]";
        QTest::newRow("escapes") << R"(\*not\* \# \\)" << R"([*not* # \|f0|l0:])";
        QTest::newRow("unmatched") << "a * b ** c" << "[a * b ** c|f0|l0:]";
        QTest::newRow("intraword underscore") << "snake_case_name" << "[snake_case_name|f0|l0:]";
        QTest::newRow("intraword star") << "a*b*c" << "[a|f0|l0:] [b|f2|l0:] [c|f0|l0:]";
        QTest::newRow("link") << "see [the **docs**](https://x.org \"t\")" << "[see |f0|l0:] [the |f0|l1:https://x.org \"t\"] [docs|f1|l1:https://x.org \"t\"]";
        QTest::newRow("wiki") << "[[Note#Part|alias]] [[Plain]]" << "[alias|f0|l2:Note#Part] [ |f0|l0:] [Plain|f0|l2:Plain]";
        QTest::newRow("inline embed") << "x ![[a.png]]" << "[x |f0|l0:] [a.png|f0|l3:a.png]";
        QTest::newRow("autolink") << "<https://kde.org>" << "[https://kde.org|f0|l4:https://kde.org]";
        QTest::newRow("bare url") << "go https://kde.org." << "[go |f0|l0:] [https://kde.org|f0|l5:https://kde.org] [.|f0|l0:]";
        QTest::newRow("math") << "$x^2$ costs $5 and 6$" << "[$x^2$|f0|l0:|v] [ costs |f0|l0:] [$5 and 6$|f0|l0:|v]";
        QTest::newRow("money") << "costs $5 and $6" << "[costs $5 and $6|f0|l0:]";
        QTest::newRow("html format") << "a <b>b</b> <mark>m</mark>" << "[a |f0|l0:] [b|f1|l0:] [ |f0|l0:] [m|f16|l0:]";
        QTest::newRow("html other") << "a <span class=x>b</span>" << "[a |f0|l0:] [<span class=x>|f0|l0:|v] [b|f0|l0:] [</span>|f0|l0:|v]";
        QTest::newRow("entity") << "a &amp; b" << "[a |f0|l0:] [&amp;|f0|l0:|v] [ b|f0|l0:]";
        QTest::newRow("comment") << "a %%hidden%% b" << "[a |f0|l0:] [%%hidden%%|f0|l0:|v] [ b|f0|l0:]";
        QTest::newRow("footnote") << "a[^1] b" << "[a|f0|l0:] [[^1]|f0|l0:|v] [ b|f0|l0:]";
        QTest::newRow("tag") << "#tag here" << "[#tag here|f0|l0:]";
    }
    void inlineLooks()
    {
        QFETCH(QString, md);
        QFETCH(QString, expected);
        QCOMPARE(describe(parseInline(md)), expected);
    }

    // Literal text must come back literal
    void escaping_data()
    {
        QTest::addColumn<QString>("visible");
        for (const char *s : {"a*b*c", "**not bold**", "_x_", "snake_case", "~~x~~", "==x==", "`code`", "[x](y)", "[[Note]]",
                              "<b>", "&amp;", "a \\ b", "end\\", "$5 and $6", "$5", "%%x%%", "^[x]", "100%", "a=b", "x~y",
                              "# not heading", "#tag", "> not quote", "- not list", "+ x", "* x", "1. not ordered", "2) x", "---", "***",
                              "===", "```", "~~~", "[ ] x", "![x](y.png)", "https://kde.org", "under_score_", "C++", "50 * 2 = 100"}) {
            QTest::newRow(s) << QString::fromUtf8(s);
        }
    }
    void escaping()
    {
        QFETCH(QString, visible);
        const Line l = paragraph({span(visible)});
        const QString md = serialize(l);
        const QList<Line> back = parse(md);
        QCOMPARE(back.size(), 1);
        QVERIFY2(sameLook(back.first(), l), qPrintable(md + QStringLiteral(" → ") + describe(back.first().spans)));
    }

    // Formats right next to each other
    void adjacency_data()
    {
        QTest::addColumn<int>("a");
        QTest::addColumn<int>("b");
        const int fs[] = {0, Bold, Italic, Bold | Italic, Strike, Highlight, Code, Bold | Strike};
        for (int a : fs)
            for (int b : fs)
                if (a != b)
                    QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(a).arg(b))) << a << b;
    }
    void adjacency()
    {
        QFETCH(int, a);
        QFETCH(int, b);
        for (const QList<Span> &spans : {QList<Span>{span(QStringLiteral("one"), a), span(QStringLiteral("two"), b)},
                                          QList<Span>{span(QStringLiteral("one "), a), span(QStringLiteral("two"), b)},
                                          QList<Span>{span(QStringLiteral("x"), 0), span(QStringLiteral("one"), a), span(QStringLiteral("two"), b), span(QStringLiteral("y"), 0)}}) {
            const QString md = serializeInline(spans);
            QVERIFY2(sameLook(parseInline(md), spans), qPrintable(md + QStringLiteral(" → ") + describe(parseInline(md))));
        }
    }

    void linesRoundTrip_data()
    {
        QTest::addColumn<QString>("md");
        for (const char *s : {"# Title", "## **Bold** title", "- [ ] task with [link](http://x.y)", "- [x] done ~~struck~~", "1. first",
                              "12) twelfth", "> quote *it*", "> - [ ] quoted task", "\t- nested", "![[a b.png|200]]", "![x|100](a%20b.png)",
                              "plain with `code` and **bold _mixed_**", "[[Note|alias]] and ![[inline.png]]", "#tag at start", "a $x$ b"}) {
            QTest::newRow(s) << QString::fromUtf8(s);
        }
    }
    void linesRoundTrip()
    {
        QFETCH(QString, md);
        const Line l = parse(md).first();
        const QString out = serialize(l);
        Line back = parse(out).first();
        back.indent = l.indent;
        QVERIFY2(sameLook(back, l), qPrintable(out));
    }

    void prefixes()
    {
        Line l;
        l.kind = Kind::Task;
        l.indent = 2;
        l.spans = {span(QStringLiteral("buy milk"))};
        QCOMPARE(serialize(l), QStringLiteral("\t\t- [ ] buy milk"));
        l.checked = true;
        QCOMPARE(serialize(l), QStringLiteral("\t\t- [x] buy milk"));
        l.checkChar = u'/';
        QCOMPARE(serialize(l), QStringLiteral("\t\t- [/] buy milk")); // its own mark kept
        l = Line();
        l.kind = Kind::Heading;
        l.level = 2;
        l.spans = {span(QStringLiteral("# not more"))};
        QCOMPARE(parse(serialize(l)).first().visibleText(), QStringLiteral("# not more"));
        l = Line();
        l.kind = Kind::Bullet;
        QCOMPARE(serialize(l), QStringLiteral("- "));
        l = Line();
        QCOMPARE(serialize(l), QString());
        l.quotePrefix = QStringLiteral("> ");
        QCOMPARE(serialize(l), QStringLiteral(">"));
    }

    void identicalLines()
    {
        const Line a = parse(QStringLiteral("- [ ] __x__")).first();
        Line b = a;
        QVERIFY(identical(a, b));
        b.spans.first().formats = 0;
        QVERIFY(!identical(a, b));
        b = a;
        b.checked = true;
        QVERIFY(!identical(a, b));
    }

    // Random text with random looks always reads back the same
    void fuzz_data()
    {
        QTest::addColumn<int>("seed");
        for (int s = 1; s <= 20; ++s)
            QTest::newRow(qPrintable(QString::number(s))) << s;
    }
    void fuzz()
    {
        QFETCH(int, seed);
        QRandomGenerator rng(seed);
        const QString alphabet = QStringLiteral("ab c_*~=`$%[]()<>!#\\&^|-+.1é ");
        const int looks[] = {0, 0, 0, Bold, Italic, Bold | Italic, Strike, Highlight, Code, Italic | Strike};
        for (int round = 0; round < 300; ++round) {
            QList<Span> spans;
            const int n = rng.bounded(1, 5);
            for (int k = 0; k < n; ++k) {
                QString text;
                const int len = rng.bounded(1, 7);
                for (int c = 0; c < len; ++c)
                    text += alphabet[rng.bounded(int(alphabet.size()))];
                Span s = span(text, looks[rng.bounded(int(std::size(looks)))]);
                if (rng.bounded(8) == 0) {
                    s.link = Link::Url;
                    s.href = QStringLiteral("https://x.org/p");
                    s.formats &= ~Code;
                }
                spans << s;
            }
            const Line l = paragraph(spans);
            const QString md = serialize(l);
            const QList<Line> back = parse(md);
            QVERIFY2(back.size() == 1 && sameLook(back.first(), l),
                     qPrintable(QStringLiteral("seed %1 round %2\n in:  %3\n md:  %4\n out: %5").arg(seed).arg(round).arg(describe(spans), md, back.isEmpty() ? QString() : describe(back.first().spans))));
        }
    }
};

QTEST_GUILESS_MAIN(TestMdLine)
#include "tst_mdline.moc"
