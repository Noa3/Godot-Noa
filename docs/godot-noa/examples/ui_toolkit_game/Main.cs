using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UIElements;

// Hosts three UI documents (HUD, pause menu, inventory) and runs a scripted play-through with --selftest.
// Run the project normally to play it: Escape or the Start button pauses, arrows/d-pad move, Enter/A presses, Esc/B goes back.
public partial class Main : Godot.Node3D
{
    GameUI ui;
    VisualElement hudRoot, pauseRoot, inventoryRoot;

    // Self test: godot --path . -- --selftest=/some/folder   (writes screenshots and prints PASS/FAIL lines)
    string shots;
    readonly List<(float wait, Action step)> script = new List<(float, Action)>();
    int scriptIndex;
    float scriptClock;
    int failures;

    VisualElement MakeDocument(string name, string uxml, int sortingOrder)
    {
        var host = new Godot.Node3D { Name = name };
        AddChild(host);
        var settings = new Godot.PanelSettings
        {
            ScaleMode = Godot.PanelSettings.ScaleModeEnum.WithScreenSize,
            ReferenceResolution = new Godot.Vector2I(1280, 720),
        };
        host.AddChild(new Godot.UIDocument
        {
            Name = name + "Document",
            VisualTreeAsset = Godot.ResourceLoader.Load<Godot.VisualTreeAsset>(uxml),
            PanelSettings = settings,
            SortingOrder = sortingOrder,
        });
        return GameObject.FromNode(host).GetComponent<UIDocument>().rootVisualElement;
    }

    // A stand-in for the game world behind the UI: a sky gradient and a ground strip.
    void MakeBackdrop()
    {
        var layer = new Godot.CanvasLayer { Layer = -10 };
        AddChild(layer);
        var gradient = new Godot.Gradient();
        gradient.SetColor(0, new Godot.Color(0.36f, 0.55f, 0.78f));
        gradient.SetColor(1, new Godot.Color(0.93f, 0.78f, 0.58f));
        var sky = new Godot.TextureRect
        {
            Texture = new Godot.GradientTexture2D { Gradient = gradient, FillFrom = new Godot.Vector2(0.5f, 0), FillTo = new Godot.Vector2(0.5f, 1), Width = 4, Height = 256 },
            ExpandMode = Godot.TextureRect.ExpandModeEnum.IgnoreSize,
            StretchMode = Godot.TextureRect.StretchModeEnum.Scale,
        };
        sky.SetAnchorsPreset(Godot.Control.LayoutPreset.FullRect);
        layer.AddChild(sky);
        var ground = new Godot.ColorRect { Color = new Godot.Color(0.16f, 0.22f, 0.14f) };
        ground.SetAnchorsAndOffsetsPreset(Godot.Control.LayoutPreset.BottomWide);
        ground.OffsetTop = -160;
        layer.AddChild(ground);
    }

    public override void _Ready()
    {
        MakeBackdrop();
        hudRoot = MakeDocument("Hud", "res://UI/hud.uxml", 0);
        pauseRoot = MakeDocument("Pause", "res://UI/pause.uxml", 10);
        inventoryRoot = MakeDocument("Inventory", "res://UI/inventory.uxml", 20);
        ui = new GameUI(hudRoot, pauseRoot, inventoryRoot);
        ui.quit = () => { if (shots == null) GetTree().Quit(); };

        foreach (var arg in Godot.OS.GetCmdlineUserArgs())
            if (arg.StartsWith("--selftest=")) { shots = arg.Substring("--selftest=".Length); BuildScript(); }
    }

    public override void _UnhandledInput(Godot.InputEvent e)
    {
        if (e.IsActionPressed("pause")) ui.SetPaused(!ui.paused);
        else if (e.IsActionPressed("ui_cancel")) ui.Cancel();
        else if (e is Godot.InputEventKey key && key.Pressed && key.Keycode >= Godot.Key.Key1 && key.Keycode <= Godot.Key.Key5)
            ui.SelectSlot((int)key.Keycode - (int)Godot.Key.Key1);
        else return;
        GetViewport().SetInputAsHandled();
    }

    public override void _Process(double delta)
    {
        if (shots == null || scriptIndex >= script.Count) return;
        scriptClock += (float)delta;
        if (scriptClock < script[scriptIndex].wait) return;
        scriptClock = 0;
        script[scriptIndex++].step();
    }

    // ---- scripted play-through ----------------------------------------------------------------------------------

    void Check(string what, bool ok)
    {
        if (!ok) failures++;
        Godot.GD.Print((ok ? "PASS " : "FAIL ") + what);
    }

    void Shot(string file)
    {
        Godot.DirAccess.MakeDirRecursiveAbsolute(shots);
        GetViewport().GetTexture().GetImage().SavePng(shots + "/" + file);
        Godot.GD.Print("shot " + file);
    }

    void Push(Godot.InputEvent e) => GetViewport().PushInput(e, false);

    void JoyPress(Godot.JoyButton button)
    {
        Push(new Godot.InputEventJoypadButton { ButtonIndex = button, Pressed = true });
        Push(new Godot.InputEventJoypadButton { ButtonIndex = button, Pressed = false });
    }

    void KeyPress(Godot.Key key)
    {
        Push(new Godot.InputEventKey { Keycode = key, PhysicalKeycode = key, Pressed = true });
        Push(new Godot.InputEventKey { Keycode = key, PhysicalKeycode = key, Pressed = false });
    }

    void MouseTo(Godot.Vector2 p) => Push(new Godot.InputEventMouseMotion { Position = p, GlobalPosition = p });

    void Click(VisualElement e)
    {
        var p = e.control.GetGlobalRect().GetCenter();
        MouseTo(p);
        Push(new Godot.InputEventMouseButton { ButtonIndex = Godot.MouseButton.Left, Pressed = true, Position = p, GlobalPosition = p });
        Push(new Godot.InputEventMouseButton { ButtonIndex = Godot.MouseButton.Left, Pressed = false, Position = p, GlobalPosition = p });
    }

    string FocusName()
    {
        var f = GetViewport().GuiGetFocusOwner();
        return f == null ? "" : Godot.UIElements.GetElementName(f);
    }

    bool Shown(VisualElement overlay) => overlay.ClassListContains("overlay--shown") && !overlay.ClassListContains("overlay--gone");

    void BuildScript()
    {
        void Step(float wait, Action a) => script.Add((wait, a));
        Step(1.0f, () =>
        {
            Check("HUD is bound to the Player object (coins text)", hudRoot.Q<Label>("coins").text.EndsWith("coins") && hudRoot.Q<Label>("coins").text != "0 coins");
            Check("HUD hp bar follows the data", Math.Abs(hudRoot.Q<ProgressBar>("hp").value - ui.player.hp) < 1.5f);
            Shot("01-hud.png");
            KeyPress(Godot.Key.Key3);
        });
        Step(0.4f, () =>
        {
            Check("Number key selects hotbar slot 3", hudRoot.Q("slot-2").ClassListContains("slot--selected") && !hudRoot.Q("slot-0").ClassListContains("slot--selected"));
            JoyPress(Godot.JoyButton.Start);
        });
        Step(0.6f, () =>
        {
            Check("Start button opens the pause menu", ui.paused && Shown(pauseRoot.Q("pause")));
            Check("Nothing is focused yet", FocusName() == "");
            Shot("02-pause.png");
            JoyPress(Godot.JoyButton.DpadDown);
        });
        Step(0.4f, () =>
        {
            Check("First d-pad press focuses the first button", FocusName() == "resume");
            Shot("03-pause-gamepad-focus.png");
            JoyPress(Godot.JoyButton.DpadDown);
        });
        Step(0.3f, () =>
        {
            Check("d-pad down moves focus to Inventory", FocusName() == "open-inventory");
            JoyPress(Godot.JoyButton.A);
        });
        Step(0.8f, () =>
        {
            Check("A opens the inventory and hides the pause menu", ui.inventoryOpen && Shown(inventoryRoot.Q("inventory")) && !Shown(pauseRoot.Q("pause")));
            Check("The list has focus", FocusName() == "items");
            JoyPress(Godot.JoyButton.DpadDown);
            JoyPress(Godot.JoyButton.DpadDown);
        });
        Step(0.3f, () =>
        {
            var list = inventoryRoot.Q<ListView>("items");
            Check("d-pad moves the selection in the ListView", list.selectedIndex == 1);
            Check("Detail pane shows the item", inventoryRoot.Q<Label>("item-name").text == "Mana Potion");
            Shot("04-inventory.png");
            JoyPress(Godot.JoyButton.A);
        });
        Step(0.3f, () =>
        {
            Check("A on a list item uses it", ui.uses == 1 && ui.items[1].count == 1);
            JoyPress(Godot.JoyButton.B);
        });
        Step(0.8f, () =>
        {
            Check("B goes back from the inventory to the pause menu", !ui.inventoryOpen && ui.paused && Shown(pauseRoot.Q("pause")));
            Click(pauseRoot.Q<Button>("open-options"));
        });
        Step(0.3f, () =>
        {
            Check("Mouse click opens the options", !pauseRoot.Q("options").ClassListContains("hidden"));
            var slider = pauseRoot.Q<Slider>("volume");
            var rect = slider.control.GetGlobalRect();
            var p = new Godot.Vector2(rect.Position.X + rect.Size.X * 0.25f, rect.GetCenter().Y);
            MouseTo(p);
            Push(new Godot.InputEventMouseButton { ButtonIndex = Godot.MouseButton.Left, Pressed = true, Position = p, GlobalPosition = p });
            Push(new Godot.InputEventMouseButton { ButtonIndex = Godot.MouseButton.Left, Pressed = false, Position = p, GlobalPosition = p });
        });
        Step(0.3f, () =>
        {
            var slider = pauseRoot.Q<Slider>("volume");
            Check("Clicking the slider changes the value", slider.value < 40 && slider.value > 10);
            Check("The change event updated the summary label", pauseRoot.Q<Label>("options-summary").text.StartsWith("Volume " + Mathf.RoundToInt(slider.value)));
            Click(pauseRoot.Q<Toggle>("fullscreen"));
        });
        Step(0.3f, () =>
        {
            Check("Toggle click raises ChangeEvent", pauseRoot.Q<Toggle>("fullscreen").value && pauseRoot.Q<Label>("options-summary").text.EndsWith("fullscreen"));
            MouseTo(pauseRoot.Q<Button>("quit").control.GetGlobalRect().GetCenter());
        });
        Step(0.06f, () => Shot("05-options-mouse-hover-transition.png"));
        Step(0.5f, () =>
        {
            Shot("06-options-hover.png");
            KeyPress(Godot.Key.Escape);
        });
        Step(0.9f, () =>
        {
            Check("Escape closes the pause menu", !ui.paused && !Shown(pauseRoot.Q("pause")) && pauseRoot.Q("pause").ClassListContains("overlay--gone"));
            Shot("07-back-in-game.png");
            Godot.GD.Print(failures == 0 ? "ALL PASSED" : failures + " FAILED");
            GetTree().Quit();
        });
    }
}
