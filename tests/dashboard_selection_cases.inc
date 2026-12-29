    void directDashboardSelection()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopBackend backend(nullptr, directory.path());
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"qml(
            import QtQml
            import "lovelace/DashboardSelection.js" as Selection
            QtObject {
                required property var source
                required property var backend
                function check() {
                    const path = "dashboard-tablet";
                    const views = Selection.views(source);
                    if (views.length !== 5 || views[1].cardCount !== 4 || !views[2].subview
                            || !views[3].hidden || !views[4].restricted) return "view metadata";
                    const cards = Selection.cards(source, 1);
                    if (cards.length !== 4 || cards[2].title !== "CPU" || cards[2].type !== "sensor"
                            || Selection.cards(source, 4).length) return "section and stack traversal";
                    const full = Selection.select(source, [0,1,2,3,4], [], path);
                    if (full.error || full.document.views[1].path !== undefined
                            || full.warnings.length !== 1 || !full.warnings[0].includes("custom:unknown"))
                        return "whole dashboard";
                    const part = Selection.select(source, [2,1,1], [], path);
                    if (part.error || part.warnings.length !== 1) return "partial selection warnings";
                    const saved = backend.parseLovelaceYaml(backend.lovelaceYaml(part.document));
                    if (saved.error) return saved.error;
                    const doc = saved.document;
                    if (doc.views.length !== 2 || doc.views[0].path !== "1"
                            || doc.views[1].path !== "details" || !doc.views[1].subview
                            || doc.views[1].back_path !== "/dashboard-tablet/1"
                            || doc.button_card_templates.base.color !== "red")
                        return "partial selection round trip";
                    const card = Selection.select(source, [], cards[2].path, path);
                    if (card.error || card.warnings.length !== 1 || card.document.entity !== "sensor.cpu"
                            || card.document.name !== "CPU" || card.document.views) return "standalone card";
                    const template = Selection.select(source, [], cards[3].path, path);
                    if (template.error || template.warnings.length !== 1) return "standalone template";
                    const nested = Selection.cards(source, 2);
                    if (nested.length !== 3 || nested[2].type !== "custom:auto-entities"
                            || Selection.select(source, [], nested[0].path, path).warnings.length)
                        return "nested button cards and external links";
                    const local = {views:[{title:"Home"}, {title:"Other", cards:[{
                        type:"button", tap_action:{action:"navigate", navigation_path:"/dashboard-tablet/"}
                    }]}]};
                    if (Selection.select(local, [1], [], path).warnings.length !== 1)
                        return "link to omitted home view";
                    if (source.views[1].path !== undefined || source.views.length !== 5) return "mutated source";
                    for (const rows of [[], [2], [3], [4], [-1], [1.1], [5], ["1"]]) {
                        if (!Selection.select(source, rows, [], path).error) return "invalid view accepted";
                    }
                    for (const keys of [["views",4,"cards",0], ["views",1], cards[2].path.concat("tap_action")]) {
                        if (!Selection.select(source, [], keys, path).error) return "invalid card accepted";
                    }
                    return "ok";
                }
            }
        )qml", QUrl(WHAT_DESKTOP_QML_URL "DashboardProbe.qml"));
        const auto source = QJsonDocument::fromJson(R"json({
            "button_card_templates":{"base":{"color":"red"}},
            "decluttering_templates":{"row":{"card":{"type":"entity","entity":"sensor.cpu"}}},
            "views":[
                {"title":"Home","cards":[{"type":"custom:unknown"}]},
                {"title":"Main","type":"sections","sections":[{"type":"grid","cards":[
                    {"type":"heading","heading":"System"},
                    {"type":"horizontal-stack","cards":[
                        {"type":"sensor","name":"CPU","entity":"sensor.cpu",
                         "tap_action":{"action":"navigate","navigation_path":"/dashboard-tablet/0"}},
                        {"type":"custom:decluttering-card","template":"row"}
                    ]}
                ]}]},
                {"title":"Details","path":"details","subview":true,"back_path":"/dashboard-tablet/1",
                 "cards":[
                    {"type":"button","tap_action":{"action":"navigate","navigation_path":"/other/0"}},
                    {"type":"custom:button-card","custom_fields":{"parts":{"card":{
                        "type":"custom:auto-entities","card":{"type":"entities"},"filter":{"include":[{"domain":"sensor"}]}
                    }}}}
                 ]},
                {"title":"Hidden","visible":false,"cards":[]},
                {"title":"Restricted","visible":[{"user":"x"}],"cards":[{"type":"button"}]}
            ]
        })json").object().toVariantMap();
        std::unique_ptr<QObject> probe(component.createWithInitialProperties({
            {"source", source}, {"backend", QVariant::fromValue(&backend)}
        }));
        QVERIFY2(probe, qPrintable(component.errorString()));
        const auto api = engine.newQObject(probe.get());
        QCOMPARE(api.property("check").callWithInstance(api).toString(), QStringLiteral("ok"));
    }
