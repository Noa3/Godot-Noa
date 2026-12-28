using Godot;
using System;
using System.Collections.Generic;

// Plays the imported level by script: collects the coins on the left, runs right, jumps onto the patrolling enemy and
// walks into the goal. Used as an autoload next to the Unity project's own scripts.
public partial class Playthrough : Node
{
    int frame;
    int releaseSpaceAt = -1;
    bool leftDone;
    int failures;

    // Synthetic mouse events on the Play button: drag, scroll, select; the DragProbe script on it counts what it receives.
    void PointerProbe()
    {
        var play = GetTree().CurrentScene.FindChild("Play", true, false) as Godot.Control;
        if (play == null) { Check(false, "Play button exists for the pointer probe"); return; }
        void Mouse(bool pressed, Godot.Vector2 p) => play.EmitSignal(Godot.Control.SignalName.GuiInput, new Godot.InputEventMouseButton { ButtonIndex = Godot.MouseButton.Left, Pressed = pressed, Position = p, GlobalPosition = p });
        void Move(Godot.Vector2 p, Godot.Vector2 rel) => play.EmitSignal(Godot.Control.SignalName.GuiInput, new Godot.InputEventMouseMotion { Position = p, GlobalPosition = p, Relative = rel });
        Mouse(true, new Godot.Vector2(50, 20));
        Move(new Godot.Vector2(52, 20), new Godot.Vector2(2, 0)); // below the 10 px threshold: no drag yet
        Check(DragProbe.Begins == 0, "a 2 px move does not start a drag");
        Move(new Godot.Vector2(70, 20), new Godot.Vector2(18, 0));
        Move(new Godot.Vector2(90, 20), new Godot.Vector2(20, 0));
        Mouse(false, new Godot.Vector2(90, 20));
        Check(DragProbe.Begins == 1 && DragProbe.Drags == 2 && DragProbe.Ends == 1, $"drag handlers: begin {DragProbe.Begins}, drag {DragProbe.Drags}, end {DragProbe.Ends} (expected 1, 2, 1)");
        Check(Mathf.Abs(DragProbe.DragDeltaX - 38f) < 0.01f && DragProbe.Clicks == 0, $"drag delta {DragProbe.DragDeltaX} and no click after a drag (clicks {DragProbe.Clicks})");
        Mouse(true, new Godot.Vector2(50, 20)); Mouse(false, new Godot.Vector2(50, 20));
        Check(DragProbe.Clicks == 1, $"a click without movement is a click (got {DragProbe.Clicks})");
        play.EmitSignal(Godot.Control.SignalName.GuiInput, new Godot.InputEventMouseButton { ButtonIndex = Godot.MouseButton.WheelUp, Pressed = true });
        Check(DragProbe.Scrolls == 1, $"scroll handler called once (got {DragProbe.Scrolls})");
        play.EmitSignal(Godot.Control.SignalName.FocusEntered);
        play.EmitSignal(Godot.Control.SignalName.FocusExited);
        Check(DragProbe.Selects == 1 && DragProbe.Deselects == 1, $"select/deselect handlers called (got {DragProbe.Selects}/{DragProbe.Deselects})");
    }
    bool menuStarted;
    bool menuButtonFound;
    bool finished;
    int scrollPhase;
    int scrollWait;
    Vector2 scrollCenter;
    float scrollStartNorm;
    const float JumpDistance = 3.2f; // Horizontal distance to an approaching enemy at which the jump starts.

    void Check(bool ok, string what) { GD.Print(ok ? "ok   " : "FAIL ", what); if (!ok) failures++; }
    static void Key(Key k, bool pressed) => Input.ParseInputEvent(new InputEventKey { Keycode = k, PhysicalKeycode = k, Pressed = pressed });

    public override void _Ready() { GetTree().Root.Size = new Vector2I(1152, 648); }

    public override void _PhysicsProcess(double delta)
    {
        if (finished) return;
        frame++;
        var gm = GameManager.Instance;
        if (gm == null)
        {
            if (MenuController.Instance != null && frame == 10) CheckMenuLayout();
            if (MenuController.Instance != null && frame == 12) PointerProbe();
            if (MenuController.Instance != null && frame > 10 && scrollPhase < 99) ScrollSteps();
            if (MenuController.Instance != null && !menuStarted && scrollPhase >= 99)
            {
                // Press the imported Play button like a player would.
                var play = GetTree().CurrentScene.FindChild("Play", true, false) as Godot.Button;
                if (play != null) { menuStarted = true; menuButtonFound = true; play.EmitSignal(Godot.BaseButton.SignalName.Pressed); }
            }
            if (frame > 300) Finish("GameManager never awoke");
            return;
        }
        var player = UnityEngine.GameObject.Find("Player");
        if (player == null) return;
        var pos = player.transform.position;

        if (releaseSpaceAt == frame) Key(Godot.Key.Space, false);

        if (!leftDone)
        {
            Key(Godot.Key.A, true);
            if (pos.x < -6.3f) { leftDone = true; Key(Godot.Key.A, false); }
        }
        else
        {
            var enemy = UnityEngine.GameObject.Find("Enemy");
            // Wait for the enemy to walk towards us before the jump; keep a safe distance until then.
            bool wait = false;
            if (enemy != null && enemy.activeSelf)
            {
                float d = enemy.transform.position.x - pos.x;
                float v = enemy.GetComponent<UnityEngine.Rigidbody2D>().velocity.x;
                wait = d > 0f && d < JumpDistance + 0.4f && !(v < 0f) && pos.y < 1.2f;
            }
            Key(Godot.Key.D, !wait);
            if (enemy != null && enemy.activeSelf && releaseSpaceAt < frame)
            {
                float dx = enemy.transform.position.x - pos.x;
                float evx = enemy.GetComponent<UnityEngine.Rigidbody2D>().velocity.x;
                var pc = player.GetComponent<PlayerController>();
                if (pc.grounded && dx > 0f && evx < 0f && dx < JumpDistance)
                {
                    GD.Print($"jump at frame {frame}: dx={dx:F2} evx={evx:F2} player=({pos.x:F2},{pos.y:F2})");
                    Key(Godot.Key.Space, true);
                    releaseSpaceAt = frame + 3;
                }
            }
        }
        if (gm.won) Finish("won");
        else if (gm.lives <= 0) Finish("out of lives");
        else if (frame > 2400) Finish("timeout at x=" + pos.x);
    }

    static void Mouse(Vector2 at, bool? pressed = null)
    {
        if (pressed == null) { Input.ParseInputEvent(new InputEventMouseMotion { Position = at, GlobalPosition = at }); return; }
        Input.ParseInputEvent(new InputEventMouseButton { Position = at, GlobalPosition = at, ButtonIndex = MouseButton.Left, Pressed = pressed.Value, ButtonMask = pressed.Value ? MouseButtonMask.Left : 0 });
    }

    // ScrollRect, Scrollbar and Dropdown: programmatic values, then a mouse drag with inertia, then the elastic spring back.
    void ScrollSteps()
    {
        if (scrollWait > 0) { scrollWait--; return; }
        var scene = GetTree().CurrentScene;
        var view = scene.FindChild("ScrollView", true, false) as Godot.Control;
        var go = UnityEngine.GameObject.Find("ScrollView");
        var sr = go?.GetComponent<UnityEngine.UI.ScrollRect>();
        var content = scene.FindChild("Content", true, false) as Godot.Control;
        var bar = scene.FindChild("Scrollbar Vertical", true, false) as Godot.Control;
        var handle = scene.FindChild("Handle", true, false) as Godot.Control;
        var barComp = UnityEngine.GameObject.Find("Scrollbar Vertical")?.GetComponent<UnityEngine.UI.Scrollbar>();
        switch (scrollPhase)
        {
            case 0:
            {
                Check(sr != null && content != null && barComp != null, "ScrollRect and Scrollbar components exist on the imported nodes");
                if (sr == null || content == null || barComp == null) { scrollPhase = 99; return; }
                Check(Mathf.IsEqualApprox(content.Size.Y, 400f) && Mathf.IsEqualApprox((content.GetParent() as Godot.Control).Size.Y, 200f), $"scroll content is 10 rows of 40 (400) in a 200 high viewport (got {content.Size.Y} in {(content.GetParent() as Godot.Control).Size.Y})");
                Check(Mathf.Abs(sr.verticalNormalizedPosition - 1f) < 0.001f && Mathf.Abs(barComp.size - 0.5f) < 0.001f && Mathf.Abs(barComp.value - 1f) < 0.001f, $"at the top: normalized 1, scrollbar value 1, size 0.5 (got {sr.verticalNormalizedPosition}, {barComp.value}, {barComp.size})");
                sr.verticalNormalizedPosition = 0f;
                Check(Mathf.IsEqualApprox(content.Position.Y, -200f) && barComp.value < 0.001f, $"verticalNormalizedPosition 0 moves the content to -200 and the scrollbar to 0 (got {content.Position.Y}, {barComp.value})");
                Check(handle != null && Mathf.IsEqualApprox(handle.AnchorBottom, 1f) && Mathf.IsEqualApprox(handle.AnchorTop, 0.5f), $"the handle covers the lower half of the sliding area (anchors {handle?.AnchorTop}..{handle?.AnchorBottom})");
                barComp.value = 0.5f;
                Check(Mathf.IsEqualApprox(content.Position.Y, -100f) && Mathf.Abs(sr.verticalNormalizedPosition - 0.5f) < 0.001f, $"scrollbar value 0.5 scrolls the content to -100 (got {content.Position.Y})");
                sr.verticalNormalizedPosition = 1f;
                var dd = UnityEngine.GameObject.Find("Quality")?.GetComponent<UnityEngine.UI.Dropdown>();
                var optionButton = scene.FindChild("Quality", true, false) as Godot.OptionButton;
                var caption = scene.FindChild("Label", true, false) as Godot.Label;
                var captions = new List<string>();
                foreach (var n in scene.FindChildren("Label", "", true, false)) if (n.GetParent()?.Name == "Quality" && n is Godot.Label l) captions.Add(l.Text);
                Check(dd != null && optionButton != null && dd.value == 1 && dd.options.Count == 3 && optionButton.ItemCount == 3, $"dropdown imported with 3 options and value 1 (got {dd?.value}, {dd?.options.Count})");
                Check(captions.Count == 1 && captions[0] == "Medium", $"dropdown caption shows 'Medium' (got {string.Join(",", captions)})");
                if (dd != null)
                {
                    dd.value = 2;
                    var after = new List<string>();
                    foreach (var n in scene.FindChildren("Label", "", true, false)) if (n.GetParent()?.Name == "Quality" && n is Godot.Label l) after.Add(l.Text);
                    Check(after.Count == 1 && after[0] == "High" && MenuController.Quality == 2, $"setting value 2 updates the caption ('High') and calls MenuController.SetQuality(2) (got {string.Join(",", after)}, {MenuController.Quality})");
                    dd.AddOptions(new List<string> { "Ultra" });
                    Check(dd.options.Count == 4 && optionButton.ItemCount == 4 && optionButton.GetItemText(3) == "Ultra", "AddOptions grows the list and the popup");
                }
                scrollCenter = view.GetGlobalTransformWithCanvas() * (view.Size * 0.5f - new Vector2(10, 0));
                Mouse(scrollCenter);
                scrollWait = 3;
                scrollPhase = 1;
                break;
            }
            case 1:
                Mouse(scrollCenter, true);
                scrollWait = 3;
                scrollPhase = 2;
                break;
            case 2:
                Mouse(scrollCenter + new Vector2(0, -20));
                scrollWait = 2;
                scrollPhase = 3;
                break;
            case 3:
                Mouse(scrollCenter + new Vector2(0, -60));
                scrollWait = 3;
                scrollPhase = 4;
                break;
            case 4:
                Mouse(scrollCenter + new Vector2(0, -110));
                scrollWait = 3;
                scrollPhase = 5;
                break;
            case 5:
                Check(MenuController.RowClicks == 0, $"a drag that started on a row Button did not click it (clicks {MenuController.RowClicks})");
                Check(sr.verticalNormalizedPosition < 0.8f && sr.verticalNormalizedPosition > 0.2f, $"dragging up with the mouse scrolls down (normalized {sr.verticalNormalizedPosition})");
                scrollStartNorm = sr.verticalNormalizedPosition;
                Mouse(scrollCenter + new Vector2(0, -110), false);
                scrollWait = 1;
                scrollPhase = 6;
                break;
            case 6:
                Check(sr.velocity.y > 1f || sr.verticalNormalizedPosition < scrollStartNorm - 0.0001f, $"after the release inertia keeps the content moving (velocity {sr.velocity}, normalized {scrollStartNorm} -> {sr.verticalNormalizedPosition})");
                scrollWait = 90;
                scrollPhase = 7;
                break;
            case 7:
                Check(Mathf.Abs(sr.velocity.y) < 1f && sr.verticalNormalizedPosition >= 0f && sr.verticalNormalizedPosition <= 1f, $"inertia has died down within the bounds (velocity {sr.velocity}, normalized {sr.verticalNormalizedPosition})");
                content.Position = new Vector2(0, 60f); // Pulled over the top edge.
                scrollWait = 60;
                scrollPhase = 8;
                break;
            case 8:
                Check(Mathf.Abs(content.Position.Y) < 1f, $"elastic: content that was pulled over the edge springs back to 0 (got {content.Position.Y})");
                Mouse(scrollCenter);
                scrollWait = 3;
                scrollPhase = 9;
                break;
            case 9:
                Mouse(scrollCenter, true);
                scrollWait = 3;
                scrollPhase = 10;
                break;
            case 10:
                Mouse(scrollCenter, false);
                scrollWait = 3;
                scrollPhase = 11;
                break;
            case 11:
                Check(MenuController.RowClicks == 1, $"a plain click on the row Button still fires its onClick (clicks {MenuController.RowClicks})");
                scrollPhase = 99;
                break;
        }
    }

    void CheckMenuLayout()
    {
        var scene = GetTree().CurrentScene;
        var list = scene.FindChild("List", true, false) as Godot.Control;
        Check(list != null && Mathf.IsEqualApprox(list.Size.Y, 190f) && Mathf.IsEqualApprox(list.Size.X, 300f), $"vertical layout group + content size fitter: list is 300x190 (got {list?.Size})");
        for (int i = 0; i < 3; i++)
        {
            var item = list?.GetNodeOrNull<Godot.Control>($"Item{i}");
            Check(item != null && Mathf.IsEqualApprox(item.Position.X, 20f) && Mathf.IsEqualApprox(item.Position.Y, 10f + 60f * i) && Mathf.IsEqualApprox(item.Size.X, 260f) && Mathf.IsEqualApprox(item.Size.Y, 50f),
                  $"item {i} sits at (20, {10 + 60 * i}) with size 260x50 (got {item?.Position} {item?.Size})");
        }
        var title = scene.FindChild("Title", true, false) as Godot.Control;
        var panel = scene.FindChild("Panel", true, false) as Godot.Control;
        float f = GetTree().Root.Size.X / 1280f; // Canvas Scaler: reference 1280x720, match 0.5, window 1152x648 -> 0.9
        Check(title != null && Mathf.Abs(title.GetGlobalTransformWithCanvas().BasisXform(title.Size).X - 600f * 0.9f) < 0.6f, $"canvas scaler: the 600 px wide title is 540 px on screen (got {title?.GetGlobalTransformWithCanvas().BasisXform(title.Size).X})");
        Check(panel != null && Mathf.Abs(panel.GetGlobalTransformWithCanvas().BasisXform(panel.Size).X - GetTree().Root.Size.X) < 0.6f && Mathf.Abs(panel.GetGlobalTransformWithCanvas().BasisXform(panel.Size).Y - GetTree().Root.Size.Y) < 0.6f, "canvas scaler: the stretched panel still fills the window");
    }

    void Finish(string why)
    {
        finished = true;
        Key(Godot.Key.D, false); Key(Godot.Key.A, false);
        var gm = GameManager.Instance;
        GD.Print($"playthrough ended after {frame} physics frames: {why}");
        Check(gm != null && gm.won, "the goal was reached");
        if (gm != null)
        {
            Check(gm.score == 1 + 2 + 5 + 10 + 100 + 50, $"score = coins 1+2+5+10, a stomped enemy and the goal bonus 50 from the ScriptableObject asset (got {gm.score})");
            Check(gm.lives == 3, $"no life lost (lives {gm.lives})");
            Check(gm.awakeIndex == 1, "Awake ran once");
        }
        Check(Coin.Collected == 4, $"four coins collected (got {Coin.Collected}); the inactive one stayed out");
        Check(!GameManager.CheatsRan, "the disabled script never ran Update");
        Check(UnityEngine.GameObject.Find("Enemy") == null, "enemy was destroyed by the stomp");
        Check(Coin.IconWidth == 4 && Coin.IconSheetWidth == 8 && Mathf.Abs(Coin.PivotX - 1f) < 0.01f, $"Sprite field of a coin is the second 4x4 region of the 8x4 sheet with its pivot (got {Coin.IconWidth}, sheet {Coin.IconSheetWidth}, pivot {Coin.PivotX})");
        Check(Coin.ClipLength > 0.4f && Coin.ClipLength < 0.6f, $"AudioClip field has the length of the wav, 0.5 s (got {Coin.ClipLength})");
        Check(MenuController.LoadedEvents == 1 && UnityEngine.SceneManagement.SceneManager.GetActiveScene().name == "Level", "the menu loaded the Level scene by name and sceneLoaded fired once");
        var scoreLabel = GetTree().CurrentScene.FindChild("ScoreText", true, false) as Godot.Label;
        Check(menuButtonFound, "the imported Play button started the game (onClick -> MenuController.StartGame)");
        Check(scoreLabel != null && scoreLabel.Text == "Score: " + (gm?.score ?? -1), $"the score text shows the score (got '{scoreLabel?.Text}')");
        Check(scoreLabel != null && scoreLabel.OffsetLeft == 20 && scoreLabel.OffsetTop == 20 && scoreLabel.AnchorTop == 0f && scoreLabel.GetThemeFontSize("font_size") == 24, "the score text is anchored at the top left with margin 20 and font size 24");
        Check(!UnityEngine.UnityScripts.Problems.ContainsKey("res://Assets/Scripts/Fancy.cs"), "the script that uses an unsupported API still compiled, with that statement disabled (and the level plays)");
        GD.Print(failures == 0 ? "ALL OK" : "FAILURES: " + failures);
        GetTree().Quit(failures == 0 ? 0 : 1);
    }
}
