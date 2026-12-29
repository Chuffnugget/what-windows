    void dashboardSelectionPreservesSource()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"qml(
            import QtQml
            import "lovelace/DashboardSelection.js" as Selection
            import "lovelace/Editor.js" as Editor
            QtObject {
                required property var previous
                function check() {
                    const a = {path:"kitchen", title:"Kitchen"};
                    const b = {path:"bedroom", title:"Bedroom"};
                    const c = {path:"lounge", title:"Lounge"};
                    const tabs = views => Selection.views({views});
                    const remember = (views, selected, all = false) => Selection.origin("", tabs(views), selected, all);
                    const restore = (views, prior) => Selection.restore(tabs(views), prior);
                    const match = (views, prior, expected) => {
                        const r = restore(views, prior);
                        return !r.missing && r.selected.join(",") === expected;
                    };
                    const ambiguous = (views, prior) => {
                        const r = restore(views, prior);
                        return r.missing && !r.selected.length && !r.all;
                    };

                    // A stored subset must survive a period when all omitted
                    // tabs are absent. Explicit full mode follows new tabs.
                    const prior = restore([a], previous);
                    if (prior.missing || prior.all || prior.selected.join() !== "0") return "legacy path";
                    const saved = remember([a], prior.selected, prior.all);
                    if (saved.all || saved.urlPath !== "" || !match([b,a,c], saved, "1"))
                        return "subset silently widened";
                    const full = remember([a], [0], true);
                    if (!full.all || !match([c,b,a], full, "0,1,2") || !restore([a,b], null).all)
                        return "all views";
                    if (remember([a,b], [0], true).all || !ambiguous([b], saved))
                        return "missing view";
                    if (!match([{path:"kitchen",title:"Renamed"},b], saved, "0"))
                        return "stable path";
                    const named = {title:"System"};
                    if (!match([b,named,a], remember([a,named], [1]), "1"))
                        return "unique pathless title";
                    if (!ambiguous([{},{}], remember([{},{}], [1]))
                        || !ambiguous([{title:"View 2"},{}], {all:false, views:[{path:"",title:"View 2"}]})
                        || !ambiguous([named], remember([named,named], [0]))
                        || !ambiguous([named,named], remember([named], [0]))
                        || !ambiguous([a], remember([a,a], [1])))
                        return "ambiguous identity";
                    const prefix = "x".repeat(160);
                    const x = {title:prefix + "a"};
                    const y = {title:prefix + "b"};
                    if (!match([y,x], remember([x,y], [0]), "1")) return "truncated label";

                    const old = {display:{installationId:"home"}, dashboardSource:saved, dashboardPath:"custom"};
                    const other = {urlPath:"dashboard-other",all:true,views:[]};
                    if (Editor.dashboardSource(null, old, "home") !== saved
                        || Editor.dashboardSource(null, old, "other") || Editor.dashboardSource(null, null, "home")
                        || Editor.dashboardSource(other, old, "home") !== other)
                        return "refresh source binding";
                    if (Editor.importLinkBase("custom", saved, saved, true) !== "custom"
                        || Editor.importLinkBase("", saved, saved, true) !== ""
                        || Editor.importLinkBase("custom", saved, saved, false) !== "lovelace"
                        || Editor.importLinkBase("custom", other, saved, true) !== "dashboard-other"
                        || Editor.importLinkBase("local", other, other, true) !== "local")
                        return "local link override";

                    const tile = {type:"tile",entity:"light.kitchen"};
                    const stack = {type:"vertical-stack",cards:[tile]};
                    const visibility = [{condition:"state",entity:"binary_sensor.home",state:"on"}];
                    const doc = {views:[{title:"Controls",cards:[
                        {type:"custom:button-card",lock:{enabled:true},custom_fields:{inner:{card:stack}}},
                        {type:"conditional",conditions:visibility,card:stack},
                        {type:"custom:state-switch",entity:"sensor.state",states:{on:stack}},
                        {type:"vertical-stack",visibility,cards:[tile]},
                        stack,
                        {type:"custom:button-card",lock:{enabled:false},custom_fields:{inner:{card:tile}}}
                    ],sections:[{type:"grid",visibility,cards:[tile]}]}]};
                    const available = Selection.cards(doc, 0);
                    if (available.length !== 8 || available.filter(row => row.type === "tile").length !== 2)
                        return "guarded descendants offered";
                    for (const path of [
                        ["cards",0,"custom_fields","inner","card","cards",0],
                        ["cards",1,"card"], ["cards",2,"states","on"], ["cards",3,"cards",0],
                        ["sections",0,"cards",0]
                    ]) {
                        if (!Selection.select(doc, [], ["views",0].concat(path), "").error)
                            return "guard lost through direct path";
                    }
                    const group = Selection.select(doc, [], ["views",0,"cards",0], "");
                    const plain = Selection.select(doc, [], ["views",0,"cards",4,"cards",0], "");
                    if (!group.document?.lock?.enabled || plain.document?.entity !== "light.kitchen")
                        return "ordinary selection";
                    if (Selection.select(doc, [0], [], "").document !== doc)
                        return "whole dashboard altered";
                    return "ok";
                }
            }
        )qml", QUrl(WHAT_DESKTOP_QML_URL "DashboardRefreshProbe.qml"));
        const QVariantMap prior{{"urlPath", ""}, {"all", false}, {"views", QVariantList{
            QVariantMap{{"path", "kitchen"}, {"title", "Earlier name"}}}}};
        std::unique_ptr<QObject> probe(component.createWithInitialProperties({{"previous", prior}}));
        QVERIFY2(probe, qPrintable(component.errorString()));
        const auto api = engine.newQObject(probe.get());
        QCOMPARE(api.property("check").callWithInstance(api).toString(), QStringLiteral("ok"));
    }
