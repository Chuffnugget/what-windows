    void ddcInputCapabilities() {
        using MonitorDdc::detail::parseInputs;
        const auto choices = parseInputs(
            "(prot(monitor)model(Panel)cmds(60 12)VCP(10 12 14(60 11) 60(01 0f 11 d0)62)mccs_ver(2.2))");
        QCOMPARE(choices.size(), 4);
        QCOMPARE(choices[0].toObject()["label"].toString(), QString("VGA 1"));
        QCOMPARE(choices[1].toObject()["label"].toString(), QString("DisplayPort 1"));
        QCOMPARE(choices[2].toObject()["value"].toInt(), 17);
        QCOMPARE(choices[2].toObject()["label"].toString(), QString("HDMI 1"));
        QCOMPARE(choices[3].toObject()["label"].toString(), QString("Input 0xD0"));
        for (const char *caps : {"", "(cmds(60(11 12)))", "(vcp(10 14(60 11)))", "(vcp(60))",
                                 "(vcp(60(11)))", "(vcp(60(11 11)))", "(vcp(60(11 12))",
                                 "(vcp(60(00 12)))", "(vcp(60(100 12)))", "(vcp(60(11 12 1z)))",
                                 "(vcp(60(11 12) 60(0f 10)))", "(vcp(60(11 12))vcp(60(0f 10)))"})
            QVERIFY2(parseInputs(caps).isEmpty(), caps);
        QVERIFY(parseInputs(QByteArray(17000, ' ') + "(vcp(60(11 12)))").isEmpty());
    }

    void ddcMonitorIdentity() {
        using MonitorDdc::detail::uniqueSources;
        const QString first(24, 'a'), second(24, 'b');
        const auto panel = [](const QString &id, int x) {
            return QJsonObject{{"id", id}, {"name", "Identical model"}, {"enabled", true},
                               {"mode", "extended"}, {"group", id}, {"x", x}, {"y", 0},
                               {"width", 1920}, {"height", 1080}, {"rotation", 1}};
        };
        const auto a = panel(first, 0), b = panel(second, 1920);
        const QJsonObject expected{{"available", true}, {"monitors", QJsonArray{a, b}}};
        const QMap<QString, QString> names{{first, "DISPLAY2"}, {second, "DISPLAY1"}};
        QCOMPARE(uniqueSources(expected, {b, a}, names), names);
        QVERIFY(uniqueSources(expected, {a}, names).isEmpty());
        QVERIFY(uniqueSources(expected, {a, panel(second, -1920)}, names).isEmpty());
        QVERIFY(uniqueSources(expected, {a, b}, {{first, "DISPLAY1"}, {second, "display1"}}).isEmpty());
        QVERIFY(uniqueSources(expected, {a, panel(QString(24, 'c'), 1920)}, names).isEmpty());
        auto left = a, right = b;
        left["mode"] = right["mode"] = "mirrored";
        right["x"] = 0;
        right["group"] = first;
        const QJsonArray mirror{left, right};
        QVERIFY(uniqueSources({{"available", true}, {"monitors", mirror}}, mirror, names).isEmpty());
    }

    void ddcLevelControl() {
        using namespace MonitorDdc::detail;
        int lastCode = -1, lastValue = -1, writes = 0;
        bool ignoreWrite = false;
        Reading light{51, 255}, contrast{10, 20};
        Device device{
            [&](int feature) { return feature == 0x10 ? light : feature == 0x12 ? contrast : Reading{}; },
            [&](int feature, int value) {
                ++writes;
                lastCode = feature;
                lastValue = value;
                if (!ignoreWrite)
                    (feature == 0x10 ? light : contrast).value = value;
                return true;
            },
            [] { return QJsonArray{}; }};
        QJsonObject result;
        QVERIFY(apply(device, "brightness", 20, {}, result).isEmpty());
        QCOMPARE(writes, 0);
        QCOMPARE(result["brightness"].toInt(), 20);
        QCOMPARE(result["contrast"].toInt(), 50);
        QVERIFY(!result.contains("input"));
        QVERIFY(apply(device, "brightness", 50, {}, result).isEmpty());
        QCOMPARE(lastCode, 0x10);
        QCOMPARE(lastValue, 128);
        QCOMPARE(result["brightness"].toInt(), 50);
        QVERIFY(apply(device, "contrast", 0, {}, result).isEmpty());
        QCOMPARE(lastCode, 0x12);
        QCOMPARE(lastValue, 0);
        // A one percent step on a 20-level monitor still rounds to zero, without a second write.
        QVERIFY(apply(device, "contrast", 1, {}, result).isEmpty());
        QCOMPARE(writes, 2);
        QCOMPARE(result["contrast"].toInt(), 0);
        QVERIFY(apply(device, "contrast", 100, {}, result).isEmpty());
        QCOMPARE(lastValue, 20);
        QVERIFY(!apply(device, "brightness", -1, {}, result).isEmpty());
        QVERIFY(!apply(device, "brightness", 101, {}, result).isEmpty());
        QVERIFY(!apply(device, "arbitrary", 1, {}, result).isEmpty());
        int checks = 0;
        QVERIFY(!apply(device, "brightness", 0, [&] { return ++checks == 2; }, result).isEmpty());
        QCOMPARE(checks, 2);
        for (auto bad : {Reading{0, 0}, Reading{101, 100}, Reading{0, 65536}, Reading{-1, 100}}) {
            light = bad;
            QVERIFY(!apply(device, "brightness", 0, {}, result).isEmpty());
            QVERIFY(result.isEmpty());
        }
        QCOMPARE(writes, 3);
        ignoreWrite = true;
        QVERIFY(!apply(device, "contrast", 30, {}, result).isEmpty());
        QCOMPARE(writes, 4);
        QVERIFY(result.isEmpty());
    }

    void ddcInputControl() {
        using namespace MonitorDdc::detail;
        int selected = 0x1111, writes = 0, lastCode = 0, lastValue = 0;
        bool accepted = true;
        Device device{
            [&](int feature) { return feature == 0x60 ? Reading{selected, 0} : Reading{}; },
            [&](int feature, int value) {
                ++writes;
                lastCode = feature;
                lastValue = value;
                return accepted;
            },
            [] { return parseInputs("(vcp(60(01 0F 11)))"); }};
        QJsonObject result;
        QVERIFY(apply(device, "input", 0x11, {}, result).isEmpty());
        QCOMPARE(result["input"].toInt(), 0x11);
        QCOMPARE(result["inputs"].toArray().size(), 3);
        QVERIFY(!result.contains("brightness"));
        for (int bad : {-1, 0, 0x12, 0x100, 0x1111})
            QVERIFY(!apply(device, "input", bad, {}, result).isEmpty());
        selected = 0x1112;
        QVERIFY(!apply(device, "input", 1, {}, result).isEmpty());
        QCOMPARE(writes, 0);
        selected = 0x11;
        QVERIFY(apply(device, "input", 0x0F, {}, result).isEmpty());
        QCOMPARE(writes, 1);
        QCOMPARE(lastCode, 0x60);
        QCOMPARE(lastValue, 0x0F);
        QVERIFY(result.isEmpty());
        accepted = false;
        QVERIFY(!apply(device, "input", 1, {}, result).isEmpty());
        QCOMPARE(writes, 2);
        QVERIFY(result.isEmpty());
    }
