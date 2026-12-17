import sys, os
sys.path.insert(0, sys.argv[1])
import make_case as mc
out = sys.argv[2]; os.makedirs(out, exist_ok=True)
p = mc.build_all()
p["rack_ear_r"] = mc.ear_right(p["rack_ear"])
p["speaker"] = mc.speaker_envelope()
for k, m in p.items():
    mc.stl_write(os.path.join(out, k + ".stl"), m)
# PCB slab for renders when no GLB
mc.stl_write(os.path.join(out, "pcb_box.stl"),
             mc.box(mc.PCB_X0, mc.PCB_Y0, mc.PCB_Z, mc.PCB_X0 + mc.PCB_W, mc.PCB_Y0 + mc.PCB_D, mc.PCB_TOP))
print("ok")
# slabs for section renders
sl = mc.box(-200, 22.0, -10, 400, 30.0, 60)
mc.stl_write(os.path.join(out, "sec_tray.stl"), p["tray"] ^ sl)
mc.stl_write(os.path.join(out, "sec_pcb.stl"), mc.box(mc.PCB_X0, mc.PCB_Y0, mc.PCB_Z, mc.PCB_X0 + mc.PCB_W, mc.PCB_Y0 + mc.PCB_D, mc.PCB_TOP) ^ sl)
sl2 = mc.box(-200, 0.0, -10, 400, 14.0, 60)
mc.stl_write(os.path.join(out, "sec2_tray.stl"), p["tray_mounting_holes"] ^ mc.box(-200, 8.0 - 0.0, -10, 400, 30, 60))
