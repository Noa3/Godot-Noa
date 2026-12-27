using Godot;
using System;

// Plays the imported level by script: collects the coins on the left, runs right, jumps onto the patrolling enemy and
// walks into the goal. Used as an autoload next to the Unity project's own scripts.
public partial class Playthrough : Node
{
    int frame;
    int releaseSpaceAt = -1;
    bool leftDone;
    int failures;
    bool menuStarted;
    bool menuButtonFound;
    bool finished;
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
            if (MenuController.Instance != null && !menuStarted && frame > 10)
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
        Check(UnityEngine.UnityScripts.Problems.ContainsKey("res://Assets/Scripts/Fancy.cs"), "the script that did not compile was reported as not attached");
        GD.Print(failures == 0 ? "ALL OK" : "FAILURES: " + failures);
        GetTree().Quit(failures == 0 ? 0 : 1);
    }
}
