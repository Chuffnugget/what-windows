    void dashboardNestedEditorHints()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"qml(
            import QtQml
            import "lovelace/CardOptionFields.js" as Options
            QtObject {
                function inspect() {
                    const hints = (path,type="button-card") => Options.suggestions({},path,"custom:"+type);
                    if (hints(["state",0]).styles !== "object" || hints(["state",0]).value !== "string"
                            || hints(["styles","state",0]).styles) return "state rule";
                    if (!hints(["styles","card",0]).padding || !hints(["styles","icon",0]).transform
                            || !hints(["styles","custom_fields","room",0])["justify-self"]) return "style";
                    if (hints(["custom_fields","room"]).card !== "object") return "custom field";
                    if (hints(["tap_action","confirmation"]).text !== "string") return "confirmation";
                    if (hints(["live","controls"],"advanced-camera-card").builtin !== "boolean") return "controls";
                    if (hints(["script_buttons",0],"volcano-hybrid-card").show !== "boolean") return "extra input";
                    return "";
                }
            }
        )qml",QUrl(WHAT_DESKTOP_QML_URL "EditorHints.qml"));
        QScopedPointer<QObject> object(component.create());
        QVERIFY2(object,qPrintable(component.errorString()));
        auto js = engine.newQObject(object.data());
        QCOMPARE(js.property("inspect").callWithInstance(js).toString(),QString());
    }

    void dashboardLabelAndIconKeyboard()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr,dir.path());
        auto card = QJsonDocument::fromJson(R"json({
            "type":"tile","entity":"sensor.room","icon":"mdi:home",
            "tap_action":{"action":"none"},
            "icon_tap_action":{"action":"navigate","navigation_path":"icon"}
        })json").object().toVariantMap();
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto item = [&](const char *name) { return visualChild(scene.window.contentItem(),name); };
        QTRY_VERIFY(item("lovelaceLeaf-sensor.room") && item("lovelaceIcon"));
        auto *icon = item("lovelaceIcon");
        auto *face = icon->parentItem()->parentItem();
        QVERIFY(!face->activeFocusOnTab());
        QVERIFY(icon->activeFocusOnTab());
        QSignalSpy nav(item("lovelaceLeaf-sensor.room"),SIGNAL(navigate(QString)));
        icon->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(&scene.window,Qt::Key_Space);
        QTest::keyClick(&scene.window,Qt::Key_Return);
        auto *button = QAccessible::queryAccessibleInterface(icon);
        QVERIFY(button && button->actionInterface());
        button->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
        QTRY_COMPARE(nav.size(),3);
        for (const auto &call : std::as_const(nav)) QCOMPARE(call.first().toString(),"icon");

        card = QJsonDocument::fromJson(R"json({
            "type":"custom:button-card","entity":"sensor.room","show_label":true,"label":"Indoor",
            "show_icon":false,"show_name":false,"show_state":false,
            "tap_action":{"action":"navigate","navigation_path":"room"}
        })json").object().toVariantMap();
        QVERIFY(scene.object->setProperty("card",card));
        QTRY_VERIFY(item("lovelaceLabel") && item("lovelaceLabel")->isVisible());
        auto *label = item("lovelaceLabel");
        QCOMPARE(label->property("text").toString(),"Indoor");
        QVERIFY(!item("lovelaceIcon")->activeFocusOnTab());
        QVERIFY(!item("lovelaceIcon")->hasActiveFocus());
        QTRY_VERIFY(label->width()>0 && label->height()>0);
        QVERIFY(!item("lovelaceName")->isVisible());
        face = item("lovelaceIcon")->parentItem()->parentItem();
        auto *body = QAccessible::queryAccessibleInterface(face);
        QVERIFY(body && body->text(QAccessible::Name).contains("Indoor"));
        QVERIFY(face->activeFocusOnTab());
        QSignalSpy bodyNav(item("lovelaceLeaf-sensor.room"),SIGNAL(navigate(QString)));
        face->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(&scene.window,Qt::Key_Return);
        QCOMPARE(bodyNav.size(),1);
        QCOMPARE(bodyNav.first().first().toString(),"room");
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardChipRowsAndNativeOptions()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"qml(
            import QtQml
            import "lovelace/Community.js" as Community
            import "lovelace/LovelaceLayout.js" as Layout
            QtObject {
                function check() {
                    const chip = {type:"entity", entity:"sensor.cpu"};
                    const raw = {type:"custom:mushroom-chips-card", chip_size:"small", chips:[chip,chip,chip,chip]};
                    for (const alignment of ["start","end","center","justify"]) {
                        raw.alignment = alignment;
                        const c = Community.adapt(raw);
                        const tracks = Layout.tracks(c.type, c, Layout.entries(c.type,c,[],0), 340, 8);
                        const {boxes, height} = Layout.place(c.type, tracks, [48,0,52,40], 8, false);
                        const offset = alignment === "end" ? 80 : alignment === "center" ? 40 : 0;
                        const next = alignment === "end" ? 214 : alignment === "center" ? 107 : 0;
                        if (boxes[0].x !== offset || boxes[2].x !== (alignment === "justify" ? 214 : offset+134)
                                || boxes[1].height !== 0 || boxes[2].y !== 0 || height !== 100
                                || boxes[3].x !== next || boxes[3].y !== 60) return alignment+" "+JSON.stringify(boxes);
                    }
                    const rows = {type:"custom:auto-entities", card:{type:"entities"}, unique:true,
                        entities:[{entity:"sensor.cpu",name:"CPU"}], filter:{include:[
                        {entity_id:"sensor.cpu",options:{name:"CPU"}},
                        {entity_id:"sensor.cpu",options:{name:"Other"}}]}};
                    const list = Community.adapt(rows).entities;
                    if (list.length !== 2 || list[1].name !== "Other") return "distinct labels";
                    rows.unique = "entity";
                    if (Community.adapt(rows).entities.length !== 1) return "unique entity";
                    rows.unique = false;
                    if (Community.adapt(rows).entities.length !== 3) return "duplicates allowed";
                    const base = {type:"custom:blind-card",entity:"cover.kitchen"};
                    if (!Community.adapt(base)._whatBlind || Community.adapt(Object.assign({},base,{invert_commands:true}))._whatBlind
                            || Community.adapt(Object.assign({},base,{invert_percentage:true}))._whatBlind
                            || Community.adapt(Object.assign({},base,{entity:"switch.blind"}))._whatBlind) return "unexpected motor controls";
                    const number = {type:"custom:mushroom-number-card", entity:"number.target",icon_color:"#679ac3"};
                    if (Community.adapt(number).color !== "#679ac3") return "literal icon colour";
                    number.icon_color = "[[[ return 'pink' ]]]";
                    if (Community.adapt(number).color) return "scripted colour";
                    return "ok";
                }
            }
        )qml",QUrl(WHAT_DESKTOP_QML_URL "ChipChecks.qml"));
        std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object,qPrintable(component.errorString()));
        const auto api = engine.newQObject(object.get());
        QCOMPARE(api.property("check").callWithInstance(api).toString(), QStringLiteral("ok"));
    }

    void dashboardBlindKeepsOptionsAndPermissions()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","lab"},{"enabled",true}}});
        home.setRoute("lab","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        const auto parsed = backend.parseLovelaceYaml(QStringLiteral(
            "type: custom:blind-card\nentities:\n"
            "  - {entity: cover.study, name: Office, title_position: bottom, buttons_position: left, blind_color: '#ffd580'}\n"
            "  - {entity: cover.window, name: Window, title_position: top, buttons_position: right, blind_color: '#88ccee'}\n"));
        QVERIFY2(parsed["error"].toString().isEmpty(), qPrintable(parsed["error"].toString()));
        Scene scene(backend,"lovelace/LovelaceCard.qml", {{"width",360},{"card",parsed["document"]},
            {"board",QVariantMap{{"editing",false}}},{"installationId","lab"},{"live",true}});
        QVERIFY2(scene.object, qPrintable(scene.errors));
        QTRY_COMPARE(requests.size(),1);
        const auto message = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(message["bindings"].toArray().size(), 2);
        const QJsonObject stop{{"id","cover.stop_cover"},{"label","Stop"}};
        QJsonArray commands{QJsonObject{{"id","cover.open_cover"},{"label","Open"}},stop,
                                  QJsonObject{{"id","cover.close_cover"},{"label","Close"}}};
        const auto send = [&](QString type, bool allowStop, int position) {
            QJsonArray rows;
            for (const auto &key : {"cover.study", "cover.window"})
                rows.append(QJsonObject{{"entity_id",key},{"domain","cover"},{"state","open"},{"available",true},
                    {"attributes",QJsonObject{{"current_position",position}}},{"capabilities",commands},
                    {"actions",allowStop ? QJsonArray{stop} : QJsonArray{}}});
            home.receiveMessage("lab","route",QJsonObject{{"type",type},{"id",message["id"]},{"ok",true},{"rows",rows}}.toVariantMap());
        };
        send("desktop_result",true,35);
        const auto child = [&](const QString &target, const QString &name) -> QQuickItem * {
            auto *leaf = visualChild(scene.window.contentItem(),"lovelaceLeaf-cover." + target);
            return leaf ? visualChild(leaf,name) : nullptr;
        };
        QTRY_VERIFY_WITH_TIMEOUT(child("study","desktopAction-cover.stop_cover"), 2000);
        scene.window.resize(360,qCeil(scene.object->property("implicitHeight").toReal()));
        QTest::qWait(80);
        if (const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS"); !folder.isEmpty())
            QVERIFY(scene.window.grabWindow().save(folder + "/blinds.png"));
        const auto center = [](QQuickItem *item) { return item->mapToScene(item->boundingRect().center()); };
        for (const auto &target : {QString("study"),QString("window")}) {
            const auto first = target == "study";
            auto *blind = child(target,"desktopBlind");
            auto *name = child(target,"lovelaceName");
            auto *button = child(target,"desktopAction-cover.stop_cover");
            auto *up = child(target,"desktopAction-cover.open_cover");
            auto *down = child(target,"desktopAction-cover.close_cover");
            QVERIFY(blind && name && button && up && down);
            QVERIFY(blind->isVisible() && button->isVisible() && button->isEnabled());
            QVERIFY(!up->isEnabled() && !down->isEnabled());
            QCOMPARE(blind->property("slatColor").value<QColor>(), QColor(first ? "#ffd580" : "#88ccee"));
            QCOMPARE(blind->property("openPercent").toDouble(),35.);
            QCOMPARE(center(name).y() > center(blind).y(), first);
            QCOMPARE(center(button).x() < center(blind).x(), first);
            QVERIFY(center(up).y() < center(button).y() && center(button).y() < center(down).y());
        }
        send("desktop_states",false,80);
        QTRY_VERIFY(child("study","desktopAction-cover.stop_cover") && !child("study","desktopAction-cover.stop_cover")->isEnabled());
        QTRY_COMPARE(child("window","desktopBlind")->property("openPercent").toDouble(),80.);
        const QJsonObject position{{"name","position"},{"type","number"},{"required",true},{"min",0},{"max",100},{"step",1}};
        commands.append(QJsonObject{{"id","cover.set_cover_position"},{"label","Position"},{"fields",QJsonArray{position}}});
        send("desktop_states",false,50);
        QTRY_VERIFY(child("study","desktopSlider-cover.set_cover_position"));
        QVERIFY(!child("study","desktopSlider-cover.set_cover_position")->isEnabled());
        QTRY_COMPARE(child("study","desktopSlider-cover.set_cover_position")->property("value").toDouble(),50.);
        QTRY_VERIFY(child("study","widgetScrollBar") && !child("study","widgetScrollBar")->isVisible());
        QTest::qWait(50);
        if (const auto folder = qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS"); !folder.isEmpty())
            QVERIFY(scene.window.grabWindow().save(folder + "/blinds-position.png"));
        commands = QJsonArray{};
        send("desktop_states",false,70);
        QTRY_VERIFY(!child("study","desktopAction-cover.stop_cover"));
        QTRY_VERIFY(child("study","desktopBlind"));
        QTRY_COMPARE(child("study","desktopBlind")->property("openPercent").toDouble(),70.);
        QVERIFY(requests.isEmpty());
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardSensorRingUsesGrantedReadings()
    {
        QTemporaryDir dir;
        DesktopHomeAssistant home;
        home.setInstallations({QVariantMap{{"id","home"},{"enabled",true},{"connected",true}}});
        home.setRoute("home","route");
        DesktopBackend backend(nullptr,dir.path(),&home);
        QSignalSpy requests(&home,&DesktopHomeAssistant::request);
        auto card = QJsonDocument::fromJson(R"json({
            "type":"custom:button-card","entity":"sensor.total","name":"CPU usage",
            "aspect_ratio":"1/1","show_icon":false,"show_name":false,"show_state":false,
            "styles":{"card":[{"padding":"10%"}]},
            "custom_fields":{
                "circle":"[[[ throw 'must never run'; const p = entity.state; const t = states['sensor.heat']; return '<svg><circle stroke-dasharray=100 />%</svg>'; ]]]",
                "freq":"[[[ return states['sensor.clock'].state; ]]]",
                "load":"[[[ return states['sensor.ram'].state; ]]]"
            }
        })json").object().toVariantMap();
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",300},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId","home"},{"live",true},{"reviewRequired",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto child = [&](const char *name) {return visualChild(scene.window.contentItem(), name);};
        QTRY_VERIFY(child("communitySensorRing"));
        auto *meter = child("communitySensorRing");
        // The named sensor may already be shared. Extracted references
        // must wait for review even when a card hides its standard fields.
        QTRY_COMPARE(requests.size(),1);
        const auto preview=requests.takeFirst()[2].toJsonObject()["bindings"].toArray();
        QCOMPARE(preview.size(),1);
        QCOMPARE(preview.first().toObject()["entity_id"].toString(),"sensor.total");
        QCOMPARE(meter->property("valueText").toString(),QString("—"));
        QVERIFY(scene.object->setProperty("reviewRequired",false));
        QTRY_COMPARE(requests.size(),1);
        const auto msg = requests.takeFirst()[2].toJsonObject();
        QCOMPARE(msg["bindings"].toArray().size(),4);
        QVariantMap row{{"entity_id","sensor.total"},{"domain","sensor"},{"state","18.41475995"},
                        {"unit","%"},{"available",true},{"name","CPU usage"}};
        QVariantList rows{row};
        for (const auto &entry : QStringList{"heat","clock","ram"})
            rows.append(QVariantMap{{"entity_id","sensor."+entry},{"domain","sensor"},{"available",true},
                {"state",entry=="ram"?"35.1":entry=="heat"?"60.34375":"4400"},
                {"unit",entry=="ram"?"%":entry=="heat"?"°C":"MHz"},
                {"name",entry=="ram"?"Memory":entry=="heat"?"Temperature":"Clock"}});
        home.receiveMessage("home","route",{{"type","desktop_result"},{"id",msg["id"].toString()},
            {"ok",true},{"rows",rows}});
        QTRY_COMPARE(meter->property("valueText").toString(),QLocale().toString(18.41,'f',2)+" %");
        QVERIFY(qAbs(meter->property("fraction").toDouble()-0.1841475995)<1e-8);
        auto *leaf = child("lovelaceLeaf-sensor.total");
        QVERIFY(leaf);
        QTRY_VERIFY(qAbs(leaf->implicitHeight()-leaf->width())<2);
        QVERIFY(child("communityReading-sensor.ram"));
        if(const auto folder=qEnvironmentVariable("WHAT_FEATURE_SCREENSHOTS"); !folder.isEmpty()) {
            scene.window.resize(300,300);
            QTest::qWait(80);
            QVERIFY(scene.window.grabWindow().save(folder+"/meter.png"));
        }
        const auto update = [&](const QVariant &value,const QString &unit,bool available=true) {
            row["state"]=value;
            row["unit"]=unit;
            row["available"]=available;
            home.receiveMessage("home","route",{{"type","desktop_states"},{"id",msg["id"].toString()},{"rows",QVariantList{row}}});
        };
        update("103","%");
        QTRY_COMPARE(meter->property("fraction").toReal(),1.);
        QCOMPARE(meter->property("valueText").toString(),QString("103 %"));
        update("77","°C");
        QTRY_COMPARE(meter->property("fraction").toReal(),0.);
        QCOMPARE(meter->property("valueText").toString(),QString("77 °C"));
        update("77","%",false);
        QTRY_COMPARE(meter->property("valueText").toString(),QString("—"));
        update("64","%");
        QTRY_COMPARE(meter->property("fraction").toReal(),.64);
        scene.object->setProperty("live",false);
        QTRY_COMPARE(meter->property("valueText").toString(),QString("—"));
        card["custom_fields"] = QVariantMap{{"circle","[[[ return entity.state + '%'; ]]]"}};
        QVERIFY(scene.object->setProperty("card",card));
        QTRY_VERIFY(!child("communitySensorRing"));
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardCaptionStylesStayLiteral()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr,dir.path());
        auto card=QJsonDocument::fromJson(R"json({
            "type":"custom:button-card","entity":"sensor.room","name":"Room","show_state":true,
            "show_label":true,"label":"Inside",
            "styles":{"card":[{"font-size":"14px","text-transform":"capitalize","min-height":"112px"}],
                      "name":[{"padding-top":"4px","padding-bottom":"3px","font-size":"12px"}],
                      "state":[{"text-transform":"uppercase"}],
                      "label":[{"text-transform":"none"}]}
        })json").object().toVariantMap();
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",260},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",false}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto child = [&](const char *id){return visualChild(scene.window.contentItem(),id);};
        QTRY_VERIFY(child("lovelaceName") && child("lovelaceLabel") && child("lovelaceState"));
        auto font = [&](const char *id){return child(id)->property("font").value<QFont>();};
        QCOMPARE(font("lovelaceName").capitalization(),QFont::Capitalize);
        QCOMPARE(font("lovelaceState").capitalization(),QFont::AllUppercase);
        QCOMPARE(font("lovelaceLabel").capitalization(),QFont::MixedCase);
        QCOMPARE(font("lovelaceState").pixelSize(),14);
        QCOMPARE(font("lovelaceName").pixelSize(),12);
        QCOMPARE(child("lovelaceName")->property("topPadding").toReal(),4.);
        QCOMPARE(child("lovelaceName")->property("bottomPadding").toReal(),3.);
        QVERIFY(child("lovelaceLeaf-sensor.room")->implicitHeight()>=112);
        card["styles"]=QVariantMap{{"name",QVariantList{QVariantMap{
            {"text-transform","[[[ return 'uppercase' ]]]"},{"padding-top","90%"},{"padding-bottom","999px"}}}}};
        QVERIFY(scene.object->setProperty("card",card));
        QTRY_VERIFY(child("lovelaceName") && font("lovelaceName").capitalization()==QFont::MixedCase);
        QCOMPARE(child("lovelaceName")->property("topPadding").toReal(),0.);
        QCOMPARE(child("lovelaceName")->property("bottomPadding").toReal(),16.);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardButtonSpacingAndStateBadge()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto card = QJsonDocument::fromJson(R"json({
            "type":"custom:button-card","entity":"sensor.room","name":"Room","show_state":true,
            "styles":{
                "grid":[{"grid-template-areas":"\"i n s\"","column-gap":"6px"}],
                "card":[{"padding":"8px 13px 5px"}],
                "img_cell":[{"width":"32px","height":"36px","border-radius":"11px"}],
                "icon":[{"width":"14px","transform":"translateY(-1px)"}],
                "state":[{"padding":"5px 9px","background":"#405060","border-radius":"20px"}]
            },
            "state":[{"operator":"default","styles":{"card":[{"padding":"2px 17px 7px 11px"}]}}]
        })json").object().toVariantMap();
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto item = [&](const char *id) { return visualChild(scene.window.contentItem(),id); };
        auto *leaf = item("lovelaceLeaf-sensor.room");
        auto *icon = item("lovelaceIcon");
        auto *state = item("lovelaceState");
        auto *glyph = item("lovelaceGlyph");
        QVERIFY(leaf && icon && state && glyph);
        QTRY_VERIFY(icon->width()==32. && state->width()>20.);
        QCOMPARE(icon->mapToItem(leaf,QPointF()).x(),11.);
        QCOMPARE(state->mapToItem(leaf,QPointF(state->width(),0)).x(),leaf->width()-17.);
        QCOMPARE(icon->property("radius").toReal(),11.);
        QCOMPARE(glyph->y(),10.);
        QCOMPARE(state->property("leftPadding").toReal(),9.);
        QCOMPARE(state->property("topPadding").toReal(),5.);
        QTRY_VERIFY(item("lovelaceStateBadge"));
        auto *badge = item("lovelaceStateBadge");
        QCOMPARE(badge->property("color").value<QColor>(),QColor("#405060"));
        QTRY_VERIFY(badge->width()>18 && badge->width()<=state->width());
        QVERIFY(badge->height()<=state->height());
        QVERIFY(badge->property("radius").toReal()<=badge->height()/2);
        scene.object->setProperty("width",112);
        QTRY_VERIFY(!leaf->property("trailingState").toBool());
        QTRY_VERIFY(state->y()>=item("lovelaceName")->height());
        QTRY_VERIFY(badge->width()<=state->width() && badge->x()>=0);
        QVERIFY(icon->mapToItem(leaf,QPointF()).x()>=0);
        scene.object->setProperty("width",360);
        card.remove("state");
        QVERIFY(scene.object->setProperty("card",card));
        QTRY_VERIFY(item("lovelaceIcon") && item("lovelaceLeaf-sensor.room")
            && item("lovelaceIcon")->mapToItem(item("lovelaceLeaf-sensor.room"),QPointF()).x()==13.);
        QTRY_COMPARE(item("lovelaceIcon")->mapToItem(item("lovelaceLeaf-sensor.room"),QPointF()).y(),8.);
        QTRY_COMPARE(item("lovelaceLeaf-sensor.room")->implicitHeight(),49.);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardButtonRowPreservesFractionalColumns()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto card = QJsonDocument::fromJson(R"json({
            "type":"custom:button-card",
            "styles":{
                "card":[{"padding":"0 13px 10px"}],
                "grid":[{"grid-template-areas":"\"z y x\""},{"grid-template-columns":"0.85fr 0.85fr 1.5fr"},{"gap":"8px"}]
            },
            "custom_fields":{
                "x":{"card":{"type":"custom:button-card","entity":"sensor.c"}},
                "y":{"card":{"type":"custom:button-card","entity":"sensor.b"}},
                "z":{"card":{"type":"custom:button-card","entity":"sensor.a"}}
            }
        })json").object().toVariantMap();
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",682},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",true}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        auto *root = qobject_cast<QQuickItem *>(scene.object.get());
        QVERIFY(root);
        const auto box = [&](const QString &entity) {
            auto *leaf = visualChild(root,"lovelaceLeaf-sensor." + entity);
            return leaf ? leaf->mapRectToItem(root,leaf->boundingRect()) : QRectF();
        };
        QTRY_COMPARE(box("a").width(),170.);
        QTRY_COMPARE(box("b").width(),170.);
        QTRY_COMPARE(box("c").width(),300.);
        // LayoutGroup assigns widths before the deferred height/position pass.
        QTRY_COMPARE(box("b").left(),191.);
        QCOMPARE(box("a").left(),13.);
        QCOMPARE(box("c").right(),root->width()-13.);
        QCOMPARE(box("c").left()-box("b").right(),8.);
        QTRY_COMPARE(root->implicitHeight(),box("c").bottom()+10.);
        root->setWidth(306);
        QTRY_VERIFY(box("c").top() >= box("a").bottom()+8.);
        QCOMPARE(box("c").left(),13.);
        QCOMPARE(box("a").width(),box("c").width());
        root->setWidth(682);
        QTRY_COMPARE(box("c").width(),300.);
        // An unsupported declaration must not partially change the layout.
        card["styles"] = QVariantMap{
            {"card",QVariantList{QVariantMap{{"padding","8px var(--inset)"}}}},
            {"grid",QVariantList{QVariantMap{{"grid-template-areas","\"z y x\""},
                {"grid-template-columns","1fr 0fr 2fr"},{"gap","calc(10px)"}}}}};
        QVERIFY(root->setProperty("card",card));
        QTRY_VERIFY(box("a").width() > 200. && box("a").width() == box("c").width());
        QCOMPARE(box("a").left(),0.);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardButtonSpacingFallback()
    {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        auto card = QJsonDocument::fromJson(R"json({
            "type":"custom:button-card","entity":"sensor.room","show_state":true,
            "styles":{"card":[{"padding":"10%","border-radius":"10%"}],
                "img_cell":[{"width":"24px","height":"30px"}],
                "icon":[{"width":"14px","transform":"translateX(8px)"}]}
        })json").object().toVariantMap();
        Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",200},{"card",card},
            {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",false}});
        QVERIFY2(scene.object,qPrintable(scene.errors));
        const auto item = [&](const char *id) { return visualChild(scene.window.contentItem(),id); };
        auto *leaf = item("lovelaceLeaf-sensor.room");
        auto *icon = item("lovelaceIcon");
        QVERIFY(leaf && icon);
        QTRY_VERIFY(icon->width()==24. && leaf->width()>0.);
        QCOMPARE(icon->mapToItem(leaf,QPointF()).y(),20.);
        QCOMPARE(item("lovelaceGlyph")->x(),10.);
        QCOMPARE(leaf->property("radius").toReal(),std::min(leaf->width(),leaf->height())*.1);
        scene.object->setProperty("width",100);
        QTRY_COMPARE(icon->mapToItem(leaf,QPointF()).y(),10.);
        const auto change = [&](const QVariant &value) {
            card["styles"] = QVariantMap{{"card",QVariantList{QVariantMap{{"padding",value}}}},
                {"icon",QVariantList{QVariantMap{{"transform","translateY(-1px) scale(0)"}}}},
                {"state",QVariantList{QVariantMap{{"padding","7px -2px"},{"background","url(file://fake)"}}}}};
            return scene.object->setProperty("card",card);
        };
        for (const QVariant &zero : QVariantList{0,"0","0px","0px 0 0 0px"}) {
            QVERIFY(change(zero));
            QTRY_VERIFY(item("lovelaceIcon") && item("lovelaceLeaf-sensor.room")
                && item("lovelaceIcon")->mapToItem(item("lovelaceLeaf-sensor.room"),QPointF()).y()==0.);
        }
        for (const QVariant &bad : QVariantList{false,8,"8px -1px","var(--spacing)","10% 5px",
                 "8px 8px 8px 8px 8px","[[[ return '8px'; ]]]",QString(300,'0')+"px"}) {
            QVERIFY(change(bad));
            QTRY_VERIFY(item("lovelaceIcon") && item("lovelaceLeaf-sensor.room") && item("lovelaceState"));
            leaf = item("lovelaceLeaf-sensor.room");
            QTRY_COMPARE(item("lovelaceIcon")->mapToItem(leaf,QPointF()).y(),leaf->property("inset").toReal());
            QCOMPARE(item("lovelaceState")->property("topPadding").toReal(),0.);
            QCOMPARE(item("lovelaceGlyph")->y(),0.);
            QVERIFY(!item("lovelaceStateBadge"));
        }
        QVERIFY(change("990px"));
        QTRY_VERIFY(item("lovelaceIcon") && item("lovelaceLeaf-sensor.room")
            && item("lovelaceIcon")->mapToItem(item("lovelaceLeaf-sensor.room"),QPointF()).y()==32.);
        QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
    }

    void dashboardNativeStyleHints() {
        QTemporaryDir dir;
        DesktopBackend backend(nullptr, dir.path());
        {
            const auto card = QJsonDocument::fromJson(R"json({
                "type":"custom:button-card","entity":"sensor.room","name":"Room","show_state":true,
                "styles":{
                    "grid":[{"grid-template-areas":"\"i n s\""},{"column-gap":"9px"}],
                    "name":[{"font-weight":800},{"justify-self":"end"}],
                    "state":[{"font-weight":"bold"},{"justify-self":"center"}]
                }
            })json").object().toVariantMap();
            Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
                {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",false}});
            QVERIFY2(scene.object,qPrintable(scene.errors));
            const auto item = [&](const char *name) { return visualChild(scene.window.contentItem(),name); };
            QTRY_VERIFY(item("lovelaceName") && item("lovelaceState"));
            QCOMPARE(item("lovelaceName")->property("font").value<QFont>().weight(),QFont::ExtraBold);
            QCOMPARE(item("lovelaceState")->property("font").value<QFont>().weight(),QFont::Bold);
            QCOMPARE(item("lovelaceName")->property("horizontalAlignment").toInt(),int(Qt::AlignRight));
            QCOMPARE(item("lovelaceState")->property("horizontalAlignment").toInt(),int(Qt::AlignHCenter));
            QCOMPARE(item("lovelaceName")->parentItem()->property("columnSpacing").toReal(),9.);
            auto untrusted = card;
            untrusted["styles"] = QVariantMap{
                {"name",QVariantList{QVariantMap{{"font-weight","[[[ return 900 ]]]"},{"justify-self","bogus"}}}},
                {"state",QVariantList{QVariantMap{{"font-weight",10000}}}},
                {"grid",QVariantList{QVariantMap{{"column-gap","999px"}}}}};
            QVERIFY(scene.object->setProperty("card",untrusted));
            QTRY_VERIFY(item("lovelaceName") && item("lovelaceState") &&
                        item("lovelaceName")->property("font").value<QFont>().weight()==QFont::DemiBold);
            QCOMPARE(item("lovelaceState")->property("font").value<QFont>().weight(),QFont::Normal);
            QCOMPARE(item("lovelaceName")->property("horizontalAlignment").toInt(),int(Qt::AlignHCenter));
            QCOMPARE(item("lovelaceName")->parentItem()->property("columnSpacing").toReal(),32.);
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        {
            auto card = QJsonDocument::fromJson(R"json({
                "type":"custom:button-card","entity":"sensor.room","name":"Room","show_state":true,
                "show_label":true,"label":"Indoor",
                "icon_tap_action":{"action":"navigate","navigation_path":"icon"},
                "tap_action":{"action":"navigate","navigation_path":"card"},
                "styles":{
                    "grid":[{"grid-template-areas":"\"i n s\" \"i l s\"","column-gap":"8px"},
                            {"grid-template-columns":"76px 1fr auto","grid-template-rows":"42px 38px"}],
                    "img_cell":[{"width":"48px","height":"32px","align-self":"start","justify-self":"start"},
                                {"align-items":"flex-end","justify-content":"start"}],
                    "icon":[{"width":"30px","height":"18px"}],
                    "name":[{"align-self":"start","letter-spacing":"0.5px"}],
                    "state":[{"align-self":"end","letter-spacing":"-0.25px"}],
                    "label":[{"align-self":"center"}]
                }
            })json").object().toVariantMap();
            Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",360},{"card",card},
                {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",true}});
            QVERIFY2(scene.object,qPrintable(scene.errors));
            const auto item = [&](const char *name) { return visualChild(scene.window.contentItem(),name); };
            auto *leaf = item("lovelaceLeaf-sensor.room");
            auto *name = item("lovelaceName");
            auto *label = item("lovelaceLabel");
            auto *state = item("lovelaceState");
            auto *icon = item("lovelaceIcon");
            auto *glyph = item("lovelaceGlyph");
            QVERIFY(leaf && name && label && state && icon && glyph);
            QTRY_VERIFY(leaf->property("trailingState").toBool());
            QTRY_COMPARE(icon->width(),48.);
            QCOMPARE(icon->height(),32.);
            QCOMPARE(glyph->width(),18.);
            QCOMPARE(glyph->height(),18.);
            QCOMPARE(glyph->x(),0.);
            QCOMPARE(glyph->y(),14.);
            QTRY_COMPARE(name->mapToItem(icon,QPointF()).x(),84.);
            QTRY_VERIFY(name->height() >= 42 && label->height() >= 38 && state->height() >= 80);
            QCOMPARE(name->property("verticalAlignment").toInt(),int(Qt::AlignTop));
            QCOMPARE(state->property("verticalAlignment").toInt(),int(Qt::AlignBottom));
            QCOMPARE(label->property("verticalAlignment").toInt(),int(Qt::AlignVCenter));
            QCOMPARE(name->property("font").value<QFont>().letterSpacing(),0.5);
            QCOMPARE(state->property("font").value<QFont>().letterSpacing(),-0.25);
            // A tap in the extra track margin belongs to the card.
            QSignalSpy nav(leaf,SIGNAL(navigate(QString)));
            auto object = scene.engine.newQObject(leaf);
            for (const double x : {12.,60.}) {
                const auto point = icon->mapToItem(leaf,QPointF(x,16));
                QVERIFY(!object.property("gesture").callWithInstance(object,
                    {"tap_action",scene.engine.toScriptValue(point)}).isError());
            }
            QCOMPARE(nav.size(),2);
            QCOMPARE(nav.at(0).at(0).toString(),"icon");
            QCOMPARE(nav.at(1).at(0).toString(),"card");
            scene.object->setProperty("width",126);
            QTRY_VERIFY(!leaf->property("trailingState").toBool());
            QTRY_COMPARE(name->mapToItem(icon,QPointF()).x(),56.);
            QTRY_VERIFY(state->y() >= label->y() + label->height());
            scene.object->setProperty("width",360);
            QTRY_COMPARE(name->mapToItem(icon,QPointF()).x(),84.);
            // Reject whole unknown expressions. Fit the icon in a tall cell,
            // and forget prior spacing, alignment and a previously shown label.
            card["show_label"] = false;
            card["styles"] = QJsonDocument::fromJson(R"json({
                "grid":[{"grid-template-areas":"\"i n s\" \"i l s\"","column-gap":"8px"},
                        {"grid-template-columns":"100px 1fr calc(5px)","grid-template-rows":"90px bogus"}],
                "img_cell":[{"width":"32px","height":"58px","align-items":"start","justify-content":"end"}],
                "icon":[{"width":"52px","height":"52px"}],
                "name":[{"align-self":"inherit","letter-spacing":"40px"}],
                "state":[{"letter-spacing":"[[[ return '2px'; ]]]"}]
            })json").object().toVariantMap();
            QVERIFY(scene.object->setProperty("card",card));
            QTRY_VERIFY(item("lovelaceIcon") && item("lovelaceIcon")->height()==58.);
            icon = item("lovelaceIcon");
            name = item("lovelaceName");
            glyph = item("lovelaceGlyph");
            QVERIFY(name && glyph && item("lovelaceLabel") && item("lovelaceState"));
            QTRY_COMPARE(name->mapToItem(icon,QPointF()).x(),40.);
            QCOMPARE(glyph->width(),32.);
            QCOMPARE(glyph->height(),32.);
            QCOMPARE(glyph->y(),0.);
            QVERIFY(!item("lovelaceLabel")->isVisible());
            QCOMPARE(name->property("verticalAlignment").toInt(),int(Qt::AlignVCenter));
            QCOMPARE(name->property("font").value<QFont>().letterSpacing(),0.);
            QCOMPARE(item("lovelaceState")->property("font").value<QFont>().letterSpacing(),0.);
            QTRY_VERIFY(name->height() < 90);
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        {
            auto card = QJsonDocument::fromJson(R"json({
                "type":"custom:button-card","entity":"sensor.room","name":"Fan","show_state":true,
                "styles":{
                    "grid":[{"grid-template-areas":"\"i\" \"n\" \"s\"","grid-template-rows":"19px 13px 15px"}],
                    "card":[{"border-radius":0,"height":"58px"}],
                    "icon":[{"width":"17px"}],
                    "name":[{"font-size":"9px","font-weight":750}],
                    "state":[{"font-size":"9px","font-weight":"850"}]
                }
            })json").object().toVariantMap();
            Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",240},{"card",card},
                {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",false}});
            QVERIFY2(scene.object,qPrintable(scene.errors));
            const auto item = [&](const char *id) { return visualChild(scene.window.contentItem(),id); };
            QTRY_VERIFY(item("lovelaceLeaf-sensor.room") && item("lovelaceIcon") && item("lovelaceName") && item("lovelaceState"));
            auto *leaf = item("lovelaceLeaf-sensor.room");
            auto *name = item("lovelaceName");
            auto *state = item("lovelaceState");
            QCOMPARE(leaf->property("radius").toReal(),0.);
            QCOMPARE(name->property("font").value<QFont>().pixelSize(),9);
            QCOMPARE(int(name->property("font").value<QFont>().weight()),750);
            QCOMPARE(int(state->property("font").value<QFont>().weight()),850);
            QTRY_VERIFY(name->height() >= 13 && state->height() >= 15);
            QTRY_VERIFY(name->mapToItem(item("lovelaceIcon"),QPointF()).y() >= 17);
            QVERIFY(state->y() >= name->y()+name->height());
            QCOMPARE(item("lovelaceGlyph")->width(),17.);
            card["styles"] = QJsonDocument::fromJson(R"json({
                "grid":[{"grid-template-areas":"\"i n s\"","grid-template-columns":"17px auto 1fr","column-gap":"4px"}],
                "card":[{"border-radius":"0px"}],
                "icon":[{"width":"14px"}],
                "name":[{"justify-self":"start"}],
                "state":[{"justify-self":"end"}]
            })json").object().toVariantMap();
            QVERIFY(scene.object->setProperty("card",card));
            QTRY_VERIFY(item("lovelaceLeaf-sensor.room") && item("lovelaceLeaf-sensor.room")->property("trailingState").toBool());
            QTRY_VERIFY(item("lovelaceState")->width() > item("lovelaceName")->width() * 2);
            QCOMPARE(item("lovelaceLeaf-sensor.room")->property("radius").toReal(),0.);
            scene.object->setProperty("width",126);
            QTRY_VERIFY(item("lovelaceState")->y() >= item("lovelaceName")->height());
            card["styles"] = QJsonDocument::fromJson(R"json({
                "card":[{"border-radius":"var(--radius)"}],
                "name":[{"font-size":"1px","font-weight":"950"}]
            })json").object().toVariantMap();
            QVERIFY(scene.object->setProperty("card",card));
            QTRY_VERIFY(item("lovelaceLeaf-sensor.room") && item("lovelaceLeaf-sensor.room")->property("radius").toReal()>0);
            QCOMPARE(item("lovelaceName")->property("font").value<QFont>().pixelSize(),9);
            QCOMPARE(item("lovelaceName")->property("font").value<QFont>().weight(),QFont::DemiBold);
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        {
            const QString caption = "One\nTwo\nThree\nFour\nFive";
            QVariantMap card{{"type","custom:mushroom-template-card"},{"entity","sensor.room"},
                {"primary","Room"},{"secondary",caption},{"multiline_secondary",true}};
            Scene scene(backend,"lovelace/LovelaceCard.qml",{{"width",240},{"card",card},
                {"board",QVariantMap{{"editing",false}}},{"installationId",""},{"live",false},{"reviewRequired",true}});
            QVERIFY2(scene.object,qPrintable(scene.errors));
            const auto state = [&] { return visualChild(scene.window.contentItem(),"lovelaceState"); };
            QTRY_VERIFY(state() && state()->property("lineCount").toInt()==4);
            QCOMPARE(state()->property("text").toString(),caption);
            card["multiline_secondary"] = false;
            QVERIFY(scene.object->setProperty("card",card));
            QTRY_VERIFY(state() && state()->property("lineCount").toInt()==1);
            QCOMPARE(state()->property("text").toString(),"One Two Three Four Five");
            card.remove("multiline_secondary");
            QVERIFY(scene.object->setProperty("card",card));
            QTRY_VERIFY(state() && state()->property("lineCount").toInt()==2);
            QCOMPARE(state()->property("text").toString(),caption);
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        {
            const QVariantList tabs{
                QVariantMap{{"name","Chart"},{"attributes",QVariantMap{{"icon","mdi:home"}}}},
                QVariantMap{{"name","Fallback"},{"attributes",QVariantMap{{"icon","https://invalid.local/icon"}}}},
                QVariantMap{{"name","Other"},{"attributes",QVariantMap{{"icon","mdi:missing-icon-123456"}}}}};
            Scene scene(backend,"lovelace/CommunitySelector.qml",{{"width",480},{"height",62},
                {"mode","tabs"},{"source",QVariantMap{{"tabs",tabs}}}});
            QVERIFY2(scene.object,qPrintable(scene.errors));
            QTRY_VERIFY(backend.iconLibrary()->ready());
            auto *first = visualChild(scene.window.contentItem(),"communityTab-0");
            auto *external = visualChild(scene.window.contentItem(),"communityTab-1");
            auto *missing = visualChild(scene.window.contentItem(),"communityTab-2");
            QVERIFY(first && external && missing);
            QCOMPARE(first->property("tabIcon").toString(),"mdi:home");
            QTRY_VERIFY(first->property("leftPadding").toReal() > external->property("leftPadding").toReal());
            QVERIFY(external->property("tabIcon").toString().isEmpty());
            QCOMPARE(external->property("text").toString(),"Fallback");
            QCOMPARE(missing->property("leftPadding"),external->property("leftPadding"));
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
        {
            const auto type = QStringLiteral("custom:mushroom-title-card");
            Scene scene(backend,"lovelace/CardOptions.qml",{{"width",420},{"cardType",type},
                {"document",QVariantMap{{"type",type}}},{"skip",QVariantList{}}});
            QVERIFY2(scene.object,qPrintable(scene.errors));
            const auto hints = scene.engine.newQObject(scene.object.get()).property("hints");
            QCOMPARE(hints.property("title").toString(),"string");
            QCOMPARE(hints.property("subtitle").toString(),"string");
            QVERIFY(!hints.hasProperty("entity"));
            QVERIFY2(scene.warnings.isEmpty(),qPrintable(scene.warnings.join('\n')));
        }
    }
