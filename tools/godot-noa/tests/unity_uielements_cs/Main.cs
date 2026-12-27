using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UIElements;

public class Player { public string name = "Ada"; public int hp = 30; public List<Item> items = new List<Item> { new Item { label = "Sword" }, new Item { label = "Potion" } }; public bool muted { get; set; } }
public class Item { public string label; }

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
        Check("Query<Label>", root.Query<Label>().ToList().Count == 1 && root.Q<Label>("title").text == "Hello");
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
    }
    string lastSel = "";

    public override void _Process(double delta)
    {
        frame++;
        if (frame == 3)
        {
            var play = root.Q<Button>("play");
            play.control.EmitSignal(Godot.BaseButton.SignalName.Pressed);
            Check("clicked event", clicks == 1);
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
            var img = root.control.GetViewport().GetTexture().GetImage();
            Godot.GD.Print("DONE");
            GetTree().Quit();
        }
    }
}
