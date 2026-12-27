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
    bool finished;
    const float JumpDistance = 3.2f; // Horizontal distance to an approaching enemy at which the jump starts.

    void Check(bool ok, string what) { GD.Print(ok ? "ok   " : "FAIL ", what); if (!ok) failures++; }
    static void Key(Key k, bool pressed) => Input.ParseInputEvent(new InputEventKey { Keycode = k, PhysicalKeycode = k, Pressed = pressed });

    public override void _PhysicsProcess(double delta)
    {
        if (finished) return;
        frame++;
        var gm = GameManager.Instance;
        if (gm == null) { if (frame > 120) Finish("GameManager never awoke"); return; }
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

    void Finish(string why)
    {
        finished = true;
        Key(Godot.Key.D, false); Key(Godot.Key.A, false);
        var gm = GameManager.Instance;
        GD.Print($"playthrough ended after {frame} physics frames: {why}");
        Check(gm != null && gm.won, "the goal was reached");
        if (gm != null)
        {
            Check(gm.score == 1 + 2 + 5 + 10 + 100, $"score = coins 1+2+5+10 and a stomped enemy (got {gm.score})");
            Check(gm.lives == 3, $"no life lost (lives {gm.lives})");
            Check(gm.awakeIndex == 1, "Awake ran once");
        }
        Check(Coin.Collected == 4, $"four coins collected (got {Coin.Collected}); the inactive one stayed out");
        Check(!GameManager.CheatsRan, "the disabled script never ran Update");
        Check(UnityEngine.GameObject.Find("Enemy") == null, "enemy was destroyed by the stomp");
        Check(UnityEngine.UnityScripts.Problems.ContainsKey("res://Assets/Scripts/Fancy.cs"), "the script that did not compile was reported as not attached");
        GD.Print(failures == 0 ? "ALL OK" : "FAILURES: " + failures);
        GetTree().Quit(failures == 0 ? 0 : 1);
    }
}
