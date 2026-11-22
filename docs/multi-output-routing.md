# Multi-output routing

HYPERREAL exposes Main plus 16 optional stereo outputs named Pad 01 through Pad 16. Main starts enabled; the pad outputs start disabled. The plugin cannot universally create DAW mixer channels. Activate the returns you need in the DAW's instrument or plug-in output controls, then assign pads in HYPERREAL's Mixer tab or pad context menu. A pad assigned to an enabled output feeds that stereo pair only. A pad assigned to a disabled output is marked **Inactive → Main** and plays through Main until that return becomes available. Main master gain affects Main only; each pad's gain, pan and meter apply before routing.

For a typical session:

1. Insert HYPERREAL as a multi-output instrument and keep its Main return connected to the project mix.
2. In the DAW's instrument output or return controls, enable the stereo Pad outputs you want to use and make their mixer channels visible. In Cubase, look for the instrument's output activation controls; in REAPER, configure the instrument's additional output channels and routing. Exact control names depend on the host version and project setup.
3. Choose an output for each pad in HYPERREAL. The selected name can differ from the pad's number; for example, Pad 03 may feed output Pad 12. The inactive warning clears only when the requested stereo bus is enabled by the host.
4. Check that the assigned return receives sound and Main does not receive a duplicate. If you want a pad on Main, select Main for that pad.
5. Save and reopen the DAW project after configuring the returns. Confirm the host enables the same buses, HYPERREAL recalls each assignment, and sound reaches the intended return. If the host disables a bus later, expect temporary fallback to Main.

## Phase 9 entry verification

The two-host routing and recall checks are deferred by agreement until before Phase 9 work starts. Perform them in Cubase and REAPER where available. In each host, record the exact host, OS and plugin build versions, then verify: default Main playback; a single pad on an enabled separate return with no Main copy; two pads on distinct returns; two pads sharing one return; disabled-bus fallback; bus reconfiguration during a session; master gain changing Main only; multiple solos; gain and pan automation; visible meter behaviour; and save, close, restart and reopen recall. This checklist is pending hands-on host execution and is not evidence of host acceptance.
