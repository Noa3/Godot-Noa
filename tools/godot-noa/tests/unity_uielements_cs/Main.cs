using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UIElements;

public class Player { public string name = "Ada"; public int hp = 30; public List<Item> items = new List<Item> { new Item { label = "Sword" }, new Item { label = "Potion" } }; public bool muted { get; set; } }
public class Item { public string label; }
public class PanelHolder : MonoBehaviour { public PanelRenderer panel; public PanelRenderer[] docs; }

public partial class Main : Godot.Node3D
{
    int frame;
    Godot.Node3D go;
    UIDocument doc;
    VisualElement root;
    Player player = new Player();
    int clicks;
    string lastChange = "";

    void Check(string what, bool ok) { Godot.GD.Print((ok ? "PASS " : "FAIL ") + what); }

    public override void _Ready()
    {
        UnityRuntime.EnsureStarted(GetTree());
        UnityScripts.Hook(GetTree());
        go = new Godot.Node3D { Name = "HUD" };
        AddChild(go);
        var gdoc = new Godot.UIDocument { Name = "UIDocument" };
        var asset = Godot.ResourceLoader.Load<Godot.VisualTreeAsset>("res://main.uxml");
        gdoc.VisualTreeAsset = asset;
        go.AddChild(gdoc);
        doc = GameObject.FromNode(go).GetComponent<UIDocument>();
        Check("GetComponent<UIDocument>", doc != null);
        root = doc.rootVisualElement;
        Check("rootVisualElement", root != null && root.childCount == 1);

        var play = root.Q<Button>("play");
        Check("Q<Button>", play != null && play.text == "Play");
        Check("same wrapper", play == root.Q<Button>("play") && ReferenceEquals(play, root.Q("play")));
        play.clicked += () => clicks++;
        var field = root.Q<TextField>("field");
        field.RegisterValueChangedCallback(e => lastChange = e.previousValue + ">" + e.newValue);
        Check("Q by class", root.Q(className: "box").name == "panel");
        Check("Query<Label>", root.Q<Label>("title").text == "Hello");
        root.Q<Label>("title").text = "Changed";
        root.Q<Label>("title").AddToClassList("big");
        Check("class list", root.Q<Label>("title").ClassListContains("big"));

        // ListView through the Unity API
        var items = new List<string>(); for (int i = 0; i < 500; i++) items.Add("row " + i);
        var list = root.Q<ListView>("items");
        list.makeItem = () => new Label();
        list.bindItem = (e, i) => ((Label)e).text = items[i];
        list.itemsSource = items;
        list.selectionChanged += sel => { foreach (var o in sel) lastSel = (string)o; };

        // Elements built in code
        var extra = new VisualElement { name = "extra" };
        extra.Add(new Label("built in code"));
        extra.style.height = 30; extra.style.backgroundColor = new Color(1, 0, 0, 1);
        root.Q("panel").Add(extra);

        // data binding with a C# object
        var bound = new Label();
        bound.SetBinding("text", new DataBinding { dataSourcePath = new PropertyPath("name"), bindingMode = BindingMode.ToTarget });
        var hp = new Slider(0, 100);
        hp.SetBinding("value", new DataBinding { dataSourcePath = "hp" });
        var mute = root.Q<Toggle>("mute");
        mute.SetBinding("value", new DataBinding { dataSourcePath = "muted" });
        var inv = new ListView();
        inv.fixedItemHeight = 20;
        var host = new VisualElement();
        host.dataSource = player;
        host.Add(bound); host.Add(hp);
        root.Q("panel").Add(host);
        root.Q("panel").dataSource = player;   // for the toggle
        Godot.UIBinding.Update();
        Check("binding text", bound.text == "Ada");
        Check("binding slider", Math.Abs(hp.value - 30f) < 0.01f);
        player.name = "Bo"; player.hp = 66; player.muted = true;
        Godot.UIBinding.Update();
        Check("binding follows source", bound.text == "Bo" && Math.Abs(hp.value - 66f) < 0.01f && mute.value);
        hp.value = 12;
        Godot.UIBinding.Update();
        Check("binding writes source", player.hp == 12);
        list.RefreshItems();
        StageSixSetup();
        StageSevenSetup();
    }
    string lastSel = "";

    // Stage 5/6 additions: field labels, number fields, MinMaxSlider, radio buttons, TreeView, typed styles
    TreeView tree;
    string treeSel = "", expanded = "";
    string rangeChange = "", radioChange = "", intChange = "";
    void StageSixSetup()
    {
        var named = root.Q<TextField>("named");
        Check("TextField.label from UXML", named != null && named.label == "Name" && named.value == "Ada");
        Check("labelled field is still found by name and keeps its parent", named.parent != null && named.parent.name == "panel");
        named.label = "Title";
        Check("TextField.label set", named.label == "Title");
        var plain = root.Q<TextField>("field");
        Check("no label, empty string", plain.label == "");
        plain.label = "Code";
        Check("label created in code wraps the field", plain.label == "Code" && plain.parent.name == "panel" && root.Q<TextField>("field") == plain);

        var count = root.Q<IntegerField>("count");
        count.RegisterValueChangedCallback(e => intChange = e.previousValue + ">" + e.newValue);
        Check("IntegerField value", count != null && count.value == 3 && count.label == "Count");
        count.value = 7;
        Check("IntegerField change event", intChange == "3>7" && count.value == 7);
        var ratio = root.Q<FloatField>("ratio");
        Check("FloatField value", ratio != null && Math.Abs(ratio.value - 0.5f) < 1e-4f);
        var dbl = new DoubleField("Precise") { value = 1.25 };
        Check("DoubleField in code", Math.Abs(dbl.value - 1.25) < 1e-9 && dbl.label == "Precise");

        var range = root.Q<MinMaxSlider>("range");
        range.RegisterValueChangedCallback(e => rangeChange = e.previousValue + ">" + e.newValue);
        Check("MinMaxSlider from UXML", range != null && range.minValue == 2 && range.maxValue == 6 && range.lowLimit == 0 && range.highLimit == 10 && range.label == "Range");
        range.value = new Vector2(3, 8);
        Check("MinMaxSlider value and event", range.minValue == 3 && range.maxValue == 8 && rangeChange.Length > 0);
        var coded = new MinMaxSlider("Coded", 1, 4, 0, 5);
        Check("MinMaxSlider in code", coded.value == new Vector2(1, 4) && coded.highLimit == 5);

        var mode = root.Q<RadioButtonGroup>("mode");
        mode.RegisterValueChangedCallback(e => radioChange = e.previousValue + ">" + e.newValue);
        Check("RadioButtonGroup from UXML", mode != null && mode.value == 1 && System.Linq.Enumerable.Count(mode.choices) == 3);
        mode.value = 2;
        Check("RadioButtonGroup change event", radioChange == "1>2" && mode.value == 2);
        var drop = root.Q<DropdownField>("drop");
        Check("DropdownField index", drop != null && drop.index == 1 && drop.value == "b");

        tree = root.Q<TreeView>("tree");
        var rootItems = new List<TreeViewItemData<string>>
        {
            new TreeViewItemData<string>(1, "Weapons", new List<TreeViewItemData<string>>
            {
                new TreeViewItemData<string>(2, "Sword"),
                new TreeViewItemData<string>(3, "Bow"),
            }),
            new TreeViewItemData<string>(4, "Potions"),
        };
        tree.makeItem = () => new Label();
        tree.bindItem = (e, i) => ((Label)e).text = tree.GetItemDataForIndex<string>(i);
        tree.itemExpandedChanged += a => expanded += (a.isExpanded ? "+" : "-") + a.id + " ";
        tree.selectionChanged += sel => { foreach (var o in sel) treeSel = (string)o; };
        tree.SetRootItems(rootItems);
        tree.Rebuild();
        Check("TreeView collapsed shows roots", tree.GetIdForIndex(0) == 1 && tree.GetIdForIndex(1) == 4);
        tree.ExpandItem(1);
        Check("TreeView ExpandItem", tree.IsExpanded(1) && tree.GetIdForIndex(1) == 2 && tree.GetParentIdForIndex(1) == 1 && expanded == "+1 ");
        Check("TreeView GetItemDataForIndex", tree.GetItemDataForIndex<string>(2) == "Bow");
        tree.selectedIndex = 1;
        Check("TreeView selection item", treeSel == "Sword");
        tree.CollapseItem(1);
        Check("TreeView CollapseItem", !tree.IsExpanded(1) && tree.GetIdForIndex(1) == 4 && expanded == "+1 -1 ");

        // typed style values added in stages 5 and 6
        var box = new VisualElement { name = "styled" };
        root.Q("panel").Add(box);
        box.style.translate = new Translate(new Length(6), new Length(0));
        box.style.rotate = new Rotate(new Angle(10));
        box.style.scale = new Scale(new Vector2(1.5f, 1.5f));
        box.style.transitionProperty = new List<StylePropertyName> { "width", "background-color" };
        box.style.transitionDuration = new List<TimeValue> { 0.2f, new TimeValue(150, TimeUnit.Millisecond) };
        box.style.transitionTimingFunction = new List<EasingFunction> { EasingMode.EaseOut };
        box.style.textShadow = new TextShadow { offset = new Vector2(1, 2), blurRadius = 3, color = Color.black };
        box.style.backgroundSize = new BackgroundSize(BackgroundSizeType.Cover);
        box.style.backgroundRepeat = new BackgroundRepeat(Repeat.Repeat, Repeat.NoRepeat);
        box.style.backgroundPositionX = new BackgroundPosition(BackgroundPositionKeyword.Right);
        styled = box;
    }
    VisualElement styled;

    // Stage 7: PanelRenderer reload callbacks and navigation events, the way a menu script uses them: the Start button is
    // only connected inside the callback, so a callback that never runs leaves it dead.
    int reloads, lastVersion, startClicks, legacyReloads, cancels, submits;
    Button startButton;
    PanelRenderer.VersionedUIReloadCallback reloadCallback;
    Godot.UIDocument gdocNode;
    void OnStart() { startClicks++; }
    void StageSevenSetup()
    {
        gdocNode = (Godot.UIDocument)go.GetNode("UIDocument");
        var renderer = GameObject.FromNode(go).GetComponent<PanelRenderer>();
        Check("GetComponent<PanelRenderer>", renderer != null);
        Check("FindObjectsOfType<PanelRenderer> finds the panel of the UIDocument node", UnityEngine.Object.FindObjectsOfType<PanelRenderer>().Length == 1);
        Check("FindObjectOfType<UIDocument> finds it as well", UnityEngine.Object.FindObjectOfType<UIDocument>() != null);
        // A script field of type PanelRenderer, set the way an imported scene sets it: {__ref: scene, path, type, id}.
        var holder = new Godot.Node3D { Name = "Holder" };
        holder.SetMeta("unity_components", new Godot.Collections.Array { new Godot.Collections.Dictionary {
            { "script", "res://PanelHolder.cs" }, { "id", 77 },
            { "fields", new Godot.Collections.Dictionary { { "panel", new Godot.Collections.Dictionary { { "__ref", "scene" }, { "path", "../HUD" }, { "type", "script:" }, { "id", 60 } } },
                { "docs", new Godot.Collections.Array { new Godot.Collections.Dictionary { { "__ref", "scene" }, { "path", "../HUD" }, { "type", "script:" }, { "id", 60 } } } } } } } });
        AddChild(holder);
        UnityScripts.FlushNow();
        var held = GameObject.FromNode(holder).GetComponent<PanelHolder>();
        Check("a PanelRenderer field is set from a scene reference", held != null && held.panel != null && held.panel.rootVisualElement != null);
        Check("a list of PanelRenderer is set too", held != null && held.docs != null && held.docs.Length == 1 && held.docs[0] != null);
        reloadCallback = (p, rootElement, version) =>
        {
            reloads++; lastVersion = version;
            startButton = rootElement.Q<Button>("start");
            startButton.clicked -= OnStart; startButton.clicked += OnStart;
        };
        renderer.RegisterUIReloadCallback(reloadCallback);
        Check("reload callback runs at once when the tree exists", reloads == 1 && lastVersion == 1 && startButton != null);
        // A script gets a new wrapper on every GetComponent call; the callbacks must belong to the document.
        GameObject.FromNode(go).GetComponent<PanelRenderer>().RegisterUIReloadCallback((p, rootElement) => legacyReloads++);
        Check("the two-argument callback runs at once too", legacyReloads == 1);
        gdocNode.Visible = false;
        gdocNode.Visible = true;
        Check("a panel shown again runs the callbacks again with the same version", reloads == 2 && lastVersion == 1 && legacyReloads == 2);
        var panel = root.Q("panel");
        panel.RegisterCallback<NavigationCancelEvent>(e => cancels++);
        panel.RegisterCallback<NavigationSubmitEvent>(e => submits++);
        panel.control.EmitSignal(Godot.Control.SignalName.GuiInput, new Godot.InputEventAction { Action = "ui_cancel", Pressed = true });
        panel.control.EmitSignal(Godot.Control.SignalName.GuiInput, new Godot.InputEventAction { Action = "ui_accept", Pressed = true });
        Check("NavigationCancelEvent and NavigationSubmitEvent", cancels == 1 && submits == 1);
        var legacyWrapper = GameObject.FromNode(go).GetComponent<PanelRenderer>();
        legacyWrapper.UnregisterUIReloadCallback(reloadCallback);
        gdocNode.Visible = false;
        gdocNode.Visible = true;
        Check("an unregistered callback is not called again", reloads == 2 && legacyReloads == 3);
        reloads = 0;
        renderer.RegisterUIReloadCallback(reloadCallback);
        reloads = 0; // From here on only the click is checked.
        root.Q("panel").style.unityFontStyleAndWeight = FontStyle.Bold;
        root.Q("panel").style.unityTextAlign = TextAnchor.MiddleCenter;
    }

    public override void _Process(double delta)
    {
        frame++;
        if (frame == 3)
        {
            var play = root.Q<Button>("play");
            play.control.EmitSignal(Godot.BaseButton.SignalName.Pressed);
            Check("clicked event", clicks == 1);
            startButton.control.EmitSignal(Godot.BaseButton.SignalName.Pressed);
            Check("a button connected only inside the reload callback reacts to a click", startClicks == 1);
            var field = root.Q<TextField>("field");
            field.value = "xyz";
            Check("value set raises ChangeEvent", lastChange == "abc>xyz");
            ((Godot.LineEdit)field.control).Text = "typed";
            ((Godot.LineEdit)field.control).EmitSignal(Godot.LineEdit.SignalName.TextChanged, "typed");
            Check("user edit raises ChangeEvent", lastChange == "xyz>typed" && field.value == "typed");
            var list = root.Q<ListView>("items");
            Check("ListView rows virtualized", list.control.GetChildCount() > 0);
            list.selectedIndex = 5;
            Check("ListView selection item", lastSel == "row 5" && (string)list.selectedItem == "row 5");
            var shown = ((Godot.ListView)list.control).GetItemElement(0);
            Check("ListView row bound via bindItem", shown is Godot.Label l && l.Text == "row 0");
            Check("typed scale and rotate reach the control", Math.Abs(styled.control.Scale.X - 1.5f) < 0.01f && Math.Abs(styled.control.Rotation - Mathf.Deg2Rad * 10f) < 0.01f);
            Check("TreeView has rows after layout", tree.control.GetChildCount() > 0);
            var img = root.control.GetViewport().GetTexture().GetImage();
            Godot.GD.Print("DONE");
            GetTree().Quit();
        }
    }
}
