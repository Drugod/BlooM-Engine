// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only player. Feeds native movement and Use commands without changing position or inventory.
class BloomWalkPlayer : DoomPlayer
{
    int Step, WaitTime;
    bool Announced;
    bool SawShortcut, SawBarrier;
    String CurrentMap;
    virtual Vector3 Waypoint(int route, int step) { return (0,0,-99); }
    virtual bool MarkedSector(int route, int sector, bool shortcut) { return false; }

    override void PlayerThink()
    {
        if (CurrentMap != Level.MapName)
        {
            CurrentMap = Level.MapName;
            Step = WaitTime = 0;
            Announced = false;
            SawShortcut = SawBarrier = false;
        }
        if (Level.MapName == "MAP02")
        {
            if (!Announced)
            {
                Console.Printf("BLOOM WALK ARRIVED MAP02");
                Announced = true;
            }
            Super.PlayerThink();
            return;
        }

        let cmd = player.cmd;
        int route = Level.MapName == "BPR002" ? 1 : 0;
        if (!SawShortcut && MarkedSector(route, CurSector.Index(), true))
        {
            Console.Printf("BLOOM WALK CROSSED SHORTCUT %s", Level.MapName);
            SawShortcut = true;
        }
        if (!SawBarrier && MarkedSector(route, CurSector.Index(), false))
        {
            Console.Printf("BLOOM WALK CROSSED BARRIER %s", Level.MapName);
            SawBarrier = true;
        }
        cmd.forwardmove = cmd.sidemove = cmd.upmove = 0;
        cmd.buttons = 0;
        cmd.yaw = cmd.pitch = cmd.roll = 0;
        if (WaitTime > 0) WaitTime--;
        else
        {
            Vector3 waypoint = Waypoint(route, Step);
            Vector2 offset = waypoint.xy - pos.xy;
            double distance = offset.Length();
            if (Level.maptime % 350 == 0)
                Console.Printf("BLOOM WALK %s STEP %d DISTANCE %.2f", Level.MapName, Step, distance);
            if (waypoint.z >= -1)
            {
                if (distance < 3.5 && vel.xy.Length() < 1.25)
                {
                    Step++;
                    if (waypoint.z >= 0)
                    {
                        angle = waypoint.z >= 360 ? waypoint.z - 360 : waypoint.z;
                        cmd.buttons = BT_USE;
                        WaitTime = 88;
                        if (waypoint.z >= 360)
                            Console.Printf("BLOOM WALK LOCK PROBE %s", Level.MapName);
                        Vector3 next = Waypoint(route, Step);
                        if (next.z < -1)
                            Console.Printf("BLOOM WALK EXIT %s SECRETS %d/%d", Level.MapName, Level.found_secrets, Level.total_secrets);
                    }
                }
                else
                {
                    Vector2 desired = offset * min(0.42, 11.0 / max(1.0, distance));
                    Vector2 impulse = (desired - vel.xy * 0.89) * 0.72;
                    if (impulse.Length() > 0.01)
                    {
                        angle = VectorAngle(impulse.x, impulse.y);
                        cmd.forwardmove = int(min(26000.0, impulse.Length() * 8192.0));
                    }
                }
            }
        }
        Super.PlayerThink();
    }
}
