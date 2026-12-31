"""KiCad's own copper: the area on each layer, each net by itself, added up. This made exam/areas.tsv. Run it with KiCad's Python on
copies, since KiCad can write beside a file:

    /Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3 exam/areas_kicad.py board.kicad_pcb ...
"""
import collections, os, sys
import pcbnew

fine = pcbnew.FromMM(0.0005)
for path in sys.argv[1:]:
    board = pcbnew.LoadBoard(path)
    for layer in board.GetEnabledLayers().CuStack():
        nets = collections.defaultdict(pcbnew.SHAPE_POLY_SET)
        def add(item, net):
            item.TransformShapeToPolygon(nets[net], layer, 0, fine, pcbnew.ERROR_INSIDE)
        for t in board.GetTracks():
            if t.Type() == pcbnew.PCB_VIA_T:
                if t.IsOnLayer(layer) and t.FlashLayer(layer): add(t, t.GetNetCode())
            elif t.IsOnLayer(layer): add(t, t.GetNetCode())
        for p in board.GetPads():
            if p.IsOnLayer(layer) and p.FlashLayer(layer): add(p, p.GetNetCode())
        shapes = [d for d in board.GetDrawings()] + [d for f in board.GetFootprints() for d in f.GraphicalItems()]
        for d in shapes:
            if d.GetClass() == "PCB_SHAPE" and d.IsOnLayer(layer): add(d, d.GetNetCode())
        for z in list(board.Zones()) + [z for f in board.GetFootprints() for z in f.Zones()]:
            if not z.GetIsRuleArea() and z.IsOnLayer(layer): nets[z.GetNetCode()].Append(z.GetFilledPolysList(layer))
        total = 0
        for net, poly in nets.items():
            poly.Simplify()
            total += poly.Area() / 1e12
        print(os.path.basename(path).removesuffix(".kicad_pcb"), board.GetLayerName(layer) if False else pcbnew.LayerName(layer), f"{total:.4f}", sep="\t", flush=True)
