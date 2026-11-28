import sys,csv; sys.path.insert(0,'.')
import design
LCSC={'AO3400A':('C20917','Basic'),'AO3401A':('C15127','Basic'),'MMBT3904':('C20526','Basic'),'2N7002':('C8545','Basic'),'1N4148W':('C81598','Basic'),
'SS34':('C8678','Basic'),'AMS1117-3.3':('C6186','Basic'),'LMV358IDR':('C63813','Extended'),'LM386MX-1':('C23573','Extended'),'74HC4052PW':('C5646','Extended'),
'74HC4060':('C5649','Extended'),'74LVC1G123DCUR':('C352969','Extended'),'PCM1808PWR':('C55513','Extended'),'PCM5102APWR':('C107671','Extended'),
'AP63200WU':('C2071868','Extended'),'USBLC6-2SC6':('C7519','Extended'),'WS2812B':('C2761795','Extended'),'SMBJ16A':('C10211','Extended'),'SMAJ24A':('C113962','Extended'),
'ESP32-S3-WROOM-1U-N16R8':('C3013946','Extended'),'USB-C 5V':('C165948','check'),'6.8uH':('C341066','Extended'),'1.5A hold 16V':('C883133','Extended'),'600R@100MHz':('C21519','Extended'),
'RESET':('C318884','Basic'),'BOOT':('C318884','Basic'),'CONFIG':('C183624','Extended'),'RADIO DATA (mini-DIN-6)':('C77848','Extended'),'K1 SPK 2.5 mm':('C5123153','Extended'),
'K1 MIC 3.5 mm':('C20182914','Extended'),'RADIO DB9 (female)':('C75749','Extended'),'DC 6-15V':('C16214','Extended'),'PANEL SPEAKER':('C131337','Extended'),
'ETH J1':('C40877','Extended'),'ETH J2':('C40877','Extended')}
RES={'0':'C21189','10':'C22859','33':'C23140','100':'C22775','330':'C23138','1k':'C21190','2.2k':'C4190','3.3k':'C22978','4.7k':'C23162','5.1k':'C23186','8.2k':'C25981',
'10k':'C25804','22k':'C31850','30k':'C22984','33k':'C4216','47k':'C25819','100k':'C25803','470k':'C23178','1M':'C22935'}
PASS={('R',v):(c,'Basic') for v,c in RES.items()}
PASS.update({('C','100p'):('C14858','Basic'),('C','470p'):('C1620','Basic'),('C','1n'):('C1588','Basic'),('C','47n'):('C1622','Basic'),('C','330n'):('C1615','Extended'),
 ('C','100n'):('C14663','Basic'),('C','2.2u'):('C19110','Extended'),('C','22u'):('C45783','Basic'),
 ('C','47u'):('C3337','Extended'),('C','100u'):('C72474','Extended'),('C','220u'):('C2442899','Extended')})
def cap_by_fp(v,fp):
    if v=='1u': return ('C28323','Basic') if '0805' in fp else ('C15849','Basic')
    if v=='10u': return ('C13585','Basic') if '1206' in fp else ('C15850','Basic')
    return None
HAND=('J','SW3')  # through-hole, hand soldered
groups={}
for p in design.parts:
    key=(p['value'],p['fp'],p['dnp'])
    groups.setdefault(key,[]).append(p)
rows=[]
for (v,fp,dnp),ps in groups.items():
    pre=''.join(c for c in ps[0]['ref'] if c.isalpha())
    l,t=LCSC.get(v) or (cap_by_fp(v,fp) if pre=='C' else None) or PASS.get((pre,v),('',''))
    if not l and pre in ('R','C') and ps[0]['sym'] in ('R','C'): t='Basic (generic 0603/0805 - assign at order)'
    th = pre=='J' or 'THT' in fp or 'BarrelJack' in fp or 'Dsub' in fp or 'Jack_3.5' in fp or 'PinHeader' in fp or 'JST' in fp or 'TBD' in fp
    if 'USB_C' in fp: th=False
    assy='DNP' if dnp else ('Hand-solder (through-hole)' if th else 'JLC assembly')
    if 'CP_Elec' in fp: t=t or 'Extended (assign at order)'
    rows.append(dict(Comment=v,Designator=','.join(sorted((x['ref'] for x in ps),key=lambda r:(''.join(c for c in r if c.isalpha()),int(''.join(c for c in r if c.isdigit()))))),
        Qty=len(ps),Footprint=fp.split(':')[-1],LCSC=l,JLC_type=t,Assembly=assy,Note=ps[0]['note']))
rows.sort(key=lambda r:(r['Assembly'],r['Designator']))
with open('allstar_node_bom.csv','w',newline='') as f:
    w=csv.DictWriter(f,fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
from collections import Counter
print(len(rows),'lines', Counter(r['Assembly'] for r in rows), 'extended unique:',sum(1 for r in rows if r['JLC_type']=='Extended' and r['Assembly']=='JLC assembly'))
