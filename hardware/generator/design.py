# Rev A circuit description for the ESP32-S3 AllStar node.
# Each part: lib, symbol, value, footprint, pin->net map (pin numbers), block, note.
# Nets starting with '+' or equal to GND/VBUS are power nets (power symbols).
parts=[]; _cnt={}
def add(prefix,lib,sym,value,fp,pins,block,note='',unit_pins=None,dnp=False,lcsc=''):
    _cnt[prefix]=_cnt.get(prefix,0)+1
    ref=f'{prefix}{_cnt[prefix]}'
    parts.append(dict(ref=ref,lib=lib,sym=sym,value=value,fp=fp,pins=pins,block=block,note=note,dnp=dnp,lcsc=lcsc,group=G))
    return ref
FP_R='Resistor_SMD:R_0603_1608Metric'; FP_C='Capacitor_SMD:C_0603_1608Metric'; FP_C8='Capacitor_SMD:C_0805_2012Metric'; FP_C12='Capacitor_SMD:C_1206_3216Metric'
B=None; G=None
groups={}  # (block, group title) -> one-line description
def grp(title,desc=''):
    global G; G=title; groups[(B,title)]=desc
def R(v,a,b,note='',fp=FP_R,dnp=False): return add('R','Device','R',v,fp,{'1':a,'2':b},B,note,dnp=dnp)
def C(v,a,b,note='',fp=None,dnp=False):
    if fp is None: fp = FP_C if v in ('100p','1n','2.2n','470p','100n','47n','330n','2.2u','22p','39p','15p','8.2p','10p') else (FP_C8 if v in ('1u','4.7u','10u','22u') else FP_C12)
    return add('C','Device','C',v,fp,{'1':a,'2':b},B,note,dnp=dnp)
def CP(v,p,n,note='',fp=None):
    fp=fp or 'Capacitor_SMD:CP_Elec_6.3x5.4'
    return add('C','Device','C_Polarized',v,fp,{'1':p,'2':n},B,note)
def FB(a,b,note='',val='600R 500mA'): return add('FB','Device','FerriteBead_Small',val,'Inductor_SMD:L_0805_2012Metric',{'1':a,'2':b},B,note)
def NPN(b,c,e,note=''): return add('Q','Transistor_BJT','MMBT3904','MMBT3904','Package_TO_SOT_SMD:SOT-23',{'1':b,'2':e,'3':c},B,note)
def NMOS(g,d,s,val='AO3400A',note=''): return add('Q','Transistor_FET','AO3400A' if val=='AO3400A' else '2N7002',val,'Package_TO_SOT_SMD:SOT-23',{'1':g,'2':s,'3':d},B,note)
def PMOS(g,d,s,note=''): return add('Q','Transistor_FET','AO3401A','AO3401A','Package_TO_SOT_SMD:SOT-23',{'1':g,'2':s,'3':d},B,note)
def DIODE(a,k,val='1N4148W',note=''):
    if val=='SS34': return add('D','Diode','SS34','SS34','Diode_SMD:D_SMA',{'1':k,'2':a},B,note)
    return add('D','Diode','1N4148W','1N4148W','Diode_SMD:D_SOD-123',{'1':k,'2':a},B,note)
def TVS(a,k,val,note=''): return add('D','Device','D_TVS',val,'Diode_SMD:D_SMB' if val.startswith('SMBJ') else 'Diode_SMD:D_SMA',{'1':a,'2':k},B,note)
def SJ(a,b,bridged,note=''): return add('JP','Jumper','SolderJumper_2_Bridged' if bridged else 'SolderJumper_2_Open','Bridged' if bridged else 'Open','Jumper:SolderJumper-2_P1.3mm_'+('Bridged' if bridged else 'Open')+'_RoundedPad1.0x1.5mm',{'1':a,'2':b},B,note)

# ---------------- POWER ----------------
B='Power input and regulators'
grp('USB-C 5 V input','5 V sink only. ESD protection, fuse, and a P-FET that turns the USB path off when DC is plugged in.')
add('J','Connector','USB_C_Receptacle_USB2.0_16P','USB-C 5V','Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12',
    {'A4':'VBUS','A1':'GND','A5':'USB_CC1','B5':'USB_CC2','A6':'USB_DP_C','B6':'USB_DP_C','A7':'USB_DN_C','B7':'USB_DN_C','A8':None,'B8':None,'S1':'GND'},B,'5 V sink only (5.1k on CC). Front panel.')
R('5.1k','USB_CC1','GND','USB-C sink pull-down'); R('5.1k','USB_CC2','GND','USB-C sink pull-down')
add('U','Power_Protection','USBLC6-2SC6','USBLC6-2SC6','Package_TO_SOT_SMD:SOT-23-6',{'1':'USB_DP_C','6':'USB_DP','3':'USB_DN_C','4':'USB_DN','2':'GND','5':'VBUS'},B,'USB ESD')
add('F','Device','Polyfuse_Small','PTC 1.5A 24V','Fuse:Fuse_1812_4532Metric',{'1':'VBUS','2':'VBUS_F'},B)
PMOS('USB_PATH_G','VBUS_F','+5V','Ideal-diode style USB path: on when no DC input; body diode blocks back-feed into USB')
R('100k','USB_PATH_G','GND'); R('10k','VIN_DC','USB_PATH_G','DC present -> USB FET off')
grp('DC 6-15 V input','Barrel jack, fuse, surge clamp and reverse-polarity diode.')
add('J','Connector','Jack-DC','DC 6-15V','Connector_BarrelJack:BarrelJack_Horizontal',{'1':'DC_RAW','2':'GND'},B,'5.5x2.1 mm, centre positive. Rear panel. Hand-solder.')
add('F','Device','Polyfuse_Small','PTC 1.5A 24V','Fuse:Fuse_1812_4532Metric',{'1':'DC_RAW','2':'DC_F'},B,'24 V rated (the old 1206 part was 16 V)')
TVS('GND','DC_F','SMBJ18A','Clamps DC input transients; 18 V standoff so 13.8-15 V supplies never conduct, clamps below the buck 32 V limit')
DIODE('DC_F','VIN_DC','SS34','Reverse-polarity protection')
C('10u','VIN_DC','GND','25V',fp=FP_C12); C('10u','VIN_DC','GND','25V',fp=FP_C12); C('100n','VIN_DC','GND')
grp('Buck regulator 5.2 V','AP63201 (forced PWM, fixed 500 kHz: no light-load bursts in the audio band) steps DC down; the OR diode joins it to +5V.')
add('U','Regulator_Switching','AP63201WU','AP63201WU','Package_TO_SOT_SMD:TSOT-23-6',{'3':'VIN_DC','2':'VIN_DC','4':'GND','5':'BUCK_SW','6':'BUCK_BST','1':'BUCK_FB'},B,'Buck 6-15 V -> 5.2 V, 2 A, forced PWM')
C('100n','BUCK_BST','BUCK_SW','bootstrap')
add('L','Device','L','10uH','Inductor_SMD:L_Bourns_SRN6045TA',{'1':'BUCK_SW','2':'BUCK_OUT'},B,'Isat >= 2.5 A (datasheet 5 V design value)')
R('150k','BUCK_OUT','BUCK_FB','Vout = 0.8*(1+150/27) = 5.24 V'); C('100p','BUCK_OUT','BUCK_FB','feed-forward (datasheet)'); R('27k','BUCK_FB','GND')
C('22u','BUCK_OUT','GND','10V'); C('22u','BUCK_OUT','GND','10V')
DIODE('BUCK_OUT','+5V','SS34','OR-ing diode, ~5.0 V after drop')
CP('220u','+5V','GND','bulk')
grp('Input voltage monitor','Divider lets the ESP32 read the DC input voltage (15 V reads as 2.7 V).')
R('100k','VIN_DC','VIN_SENSE','VIN divider: 15 V -> 2.7 V'); R('22k','VIN_SENSE','GND'); C('100n','VIN_SENSE','GND')
grp('3.3 V regulator and analog rails','AMS1117 makes +3V3. +5VA is an RC filter (4.7 ohm + 220 uF, ~150 Hz). +3.3VA has its own small LDO so WiFi load steps cannot reach the mic bias.')
add('U','Regulator_Linear','AMS1117-3.3','AMS1117-3.3','Package_TO_SOT_SMD:SOT-223-3_TabPin2',{'3':'+5V','2':'+3V3','1':'GND'},B,'3.3 V logic and WiFi. JLC basic.')
C('10u','+5V','GND'); C('22u','+3V3','GND'); C('100n','+3V3','GND'); CP('220u','+3V3','GND','gives the AMS1117 the output ESR it wants')
R('4.7','+5V','+5VA','Analog 5 V RC filter (PCM1808 VCC, op-amps), ~60 mV drop'); C('10u','+5VA','GND'); C('100n','+5VA','GND'); CP('220u','+5VA','GND')
add('U','Regulator_Linear','XC6206PxxxMR','XC6206P332MR','Package_TO_SOT_SMD:SOT-23',{'3':'+5VA','2':'+3.3VA','1':'GND'},B,'Analog 3.3 V LDO (PCM5102A, mux, mic bias), ~20 mA'); C('1u','+5VA','GND'); C('10u','+3.3VA','GND'); C('100n','+3.3VA','GND')

# ---------------- MCU ----------------
B='ESP32-S3 module'
esp={'2':'+3V3','1':'GND','3':'ESP_EN','27':'BOOT_BTN','39':'KMIC_MIC_SENSE','38':'KMIC_PTT_SENSE','15':'ETH_CS','4':'VIN_SENSE',
 '5':'COS_DB9','6':'COS_DIN','7':'CTCSS_DET','12':'PTT_SENSE','17':'PTT_REQ','18':'PTT_HB','19':'CTCSS_ENC','20':'RX_SEL_A','21':'RX_SEL_B',
 '22':'DAC_XSMT','8':'PANEL_SPK_EN','9':None,'10':'I2S_MCLK_ESP','11':'I2S_BCLK','13':'USB_DN','14':'USB_DP','23':'I2S_WS',
 '31':'I2S_DOUT','32':'I2S_DIN','33':'STATUS_LED','34':'DRA_UART_RX','35':'ETH_MISO','37':'ETH_RST','36':'ETH_INT','26':'DRA_HL_CTL','16':'DRA_UART_TX',
 '24':'ETH_SCLK','25':'ETH_MOSI','28':None,'29':None,'30':None}
grp('ESP32-S3 module','Pin labels name each signal; the same label elsewhere is the same wire.')
add('U','RF_Module','ESP32-S3-WROOM-1','ESP32-S3-WROOM-1U-N16R8','RF_Module:ESP32-S3-WROOM-1U',esp,B,'u.FL antenna -> SMA bulkhead. IO35-37 used by octal PSRAM: leave NC.')
C('22u','+3V3','GND','near module'); C('100n','+3V3','GND','near module')
grp('Reset and boot buttons','RESET restarts. Hold BOOT while pressing RESET for USB download mode.')
R('10k','+3V3','ESP_EN'); C('1u','ESP_EN','GND','EN RC delay')
add('SW','Switch','SW_Push','RESET','Button_Switch_SMD:SW_SPST_TL3342',{'1':'ESP_EN','2':'GND'},B,'DNP: pads only. Power-cycling does the same job.',dnp=True)
R('10k','+3V3','BOOT_BTN')
grp('Front-panel CONFIG button (also BOOT)','On GPIO0. Hold while powering up = USB download mode (recovery). While running: hold 3 s = setup hotspot, 10 s = factory reset.')
add('SW','Switch','SW_Push','CONFIG','Button_Switch_THT:SW_PUSH_6mm',{'1':'BOOT_BTN','2':'GND'},B,'Front panel, on GPIO0: hold at power-up = download mode; while running 3 s = setup hotspot, 10 s = factory reset')
grp('Status LED','WS2812B RGB LED, fed from 5 V through a diode so 3.3 V data is read correctly.')
DIODE('+5V','LED_5V','1N4148W','Drops WS2812 supply to ~4.3 V so 3.3 V data is a valid high')
add('D','LED','WS2812B','WS2812B','LED_SMD:LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm',{'1':'LED_5V','3':'GND','4':'LED_DIN','2':None},B,'Status LED')
R('330','STATUS_LED','LED_DIN'); R('10k','LED_DIN','GND','holds LED data low while GPIO40 floats at boot'); C('100n','LED_5V','GND'); C('10u','LED_5V','GND','local reservoir for LED PWM current')
# ---------------- AUDIO CONVERTERS ----------------
B='Audio converters (PCM1808 ADC, PCM5102A DAC)'
grp('PCM1808 ADC (audio in)','Left channel = radio receive audio, right channel = speaker-mic audio.')
add('U','allstar','PCM1808','PCM1808PWR','Package_SO:TSSOP-14_4.4x5mm_P0.65mm',{'1':'ADC_VREF','2':'GND','3':'+5VA','4':'+3V3','5':'GND','6':'I2S_MCLK','7':'I2S_WS','8':'I2S_BCLK','9':'I2S_DIN','10':'GND','11':'GND','12':'GND','13':'ADC_INL','14':'ADC_INR'},B,'Slave mode (MD0=MD1=0), I2S (FMT=0). L = radio RX, R = speaker mic.')
C('10u','ADC_VREF','GND'); C('100n','ADC_VREF','GND'); C('10u','+5VA','GND'); C('100n','+5VA','GND'); C('10u','+3V3','GND'); C('100n','+3V3','GND')
grp('MCLK series resistor','')
R('33','I2S_MCLK_ESP','I2S_MCLK','MCLK series termination at ESP32 end')
grp('PCM5102A DAC (audio out)','Left channel = radio transmit audio, right channel = speakers. Muted until firmware releases XSMT.')
add('U','Audio','PCM5102A','PCM5102APWR','Package_SO:TSSOP-20_4.4x6.5mm_P0.65mm',{'1':'+3.3VA','2':'DAC_CAPP','3':'GND','4':'DAC_CAPM','5':'DAC_VNEG','6':'DAC_OUTL','7':'DAC_OUTR','8':'+3.3VA','9':'GND','10':'GND','11':'GND','12':'DAC_SCK','13':'I2S_BCLK','14':'I2S_DOUT','15':'I2S_WS','16':'GND','17':'DAC_XSMT','18':'DAC_LDOO','19':'GND','20':'+3V3'},B,'SCK tied low: internal PLL from BCK. FMT=0 I2S, FLT=0, DEMP=0. L = radio TX, R = speakers.')
C('2.2u','DAC_CAPP','DAC_CAPM','charge pump flying cap, 0603 X5R'); C('2.2u','DAC_VNEG','GND'); C('1u','DAC_LDOO','GND')
C('10u','+3.3VA','GND'); C('100n','+3.3VA','GND'); C('100n','+3V3','GND')
R('10k','DAC_XSMT','GND','muted until firmware releases')
R('0','DAC_SCK','GND','SCK low = internal PLL from BCK (default)'); R('0','I2S_MCLK','DAC_SCK','DNP option: clock the DAC from MCLK (256 fs) instead of its PLL',dnp=True)

# ---------------- RADIO PORT ----------------
B='Radio port: DB9 (RC210 pinout) and mini-DIN-6'
grp('Radio connectors','DB9 and mini-DIN-6 carry the same signals in parallel. Use one at a time.')
add('J','Connector','DE9_Receptacle_MountingHoles','RADIO DB9 (female)','Connector_Dsub:DSUB-9_Female_Horizontal_P2.77x2.84mm_EdgePinOffset7.70mm_Housed_MountingHolesOffset9.12mm',
    {'1':'DB9_CTCSS_ENC','2':'DB9_CTCSS_IN','3':'PTT_OUT','4':'DB9_TX','5':'DB9_RX','6':'GND','7':'DB9_COS','8':'GND','9':'GND','0':'GND'},B,'RC210-style pinout - verify gender and pins against a real RC210 cable before layout. Rear panel, hand-solder.')
add('J','Connector','Mini-DIN-6','RADIO DATA (mini-DIN-6)','allstar:MiniDIN-6_Female_Horizontal_TBD',{'1':'DIN_TX','2':'GND','3':'PTT_OUT','4':'DIN_RX9600','5':'DIN_RX1200','6':'DIN_SQL'},B,'Standard data-port pinout. Footprint to be created at layout. Rear panel, hand-solder.')
for n in ['DB9_CTCSS_IN','DB9_RX','DB9_COS','DIN_RX9600','DIN_RX1200','DIN_SQL','DB9_TX','DIN_TX','PTT_OUT','DB9_CTCSS_ENC']:
    C('100p',n,'GND','RF bypass at connector')
# COS / CTCSS input buffers
for sig,src,gpio,t in [('COS_DB9','DB9_COS','COS_DB9','COS input buffer (DB9 pin 7)'),('COS_DIN','DIN_SQL','COS_DIN','COS input buffer (mini-DIN pin 6)'),('CTCSS','DB9_CTCSS_IN','CTCSS_DET','CTCSS detect input buffer (DB9 pin 2)')]:
    grp(t,'Accepts 0-15 V logic from the radio; switches at about 1.1 V. Close the solder jumper if the radio output is open-collector.')
    R('10k','+5V',sig+'_PU','open-collector pull-up'); SJ(sig+'_PU',src,False,'Close for open-collector '+sig)
    R('33k',src,sig+'_B'); R('47k',sig+'_B','GND'); C('1n',sig+'_B','GND','stops RF rectifying in the transistor'); DIODE('GND',sig+'_B','1N4148W','reverse clamp')
    NPN(sig+'_B',gpio,'GND','threshold ~1.1 V, 0.34 mA at 12 V (simulated)'); R('10k','+3V3',gpio)
# PTT output with hardware heartbeat + max TOT
grp('PTT output and safety timers','PTT keys only while the firmware asks AND sends a heartbeat. A hardware timer drops PTT after ~180 s no matter what.')
NMOS('PTT_GATE','PTT_OUT','GND','AO3400A','PTT: open drain, 30 V')
TVS('GND','PTT_OUT','SMAJ15A','PTT line clamp: ~24 V clamp, under the AO3400A 30 V rating')
R('100k','PTT_GATE','GND','gate held low at boot/reset')
R('1k','PTT_ON','PTT_GATE','from monostable Q'); R('100k','PTT_GATE','PTT_SENSE','read-back; 100k so a misconfigured GPIO8 cannot turn the FET on')
R('100k','PTT_REQ','GND','PTT_REQ low during boot')
grp('PTT heartbeat monostable','PTT stays on only while firmware holds PTT_REQ high AND keeps pulsing PTT_HB (pulses must arrive within ~470 ms).')
add('U','74xGxx','74LVC1G123','74LVC1G123DCUR','Package_SO:VSSOP-8_2.3x2mm_P0.5mm',{'1':'GND','2':'PTT_HB','3':'PTT_REQ','5':'PTT_ON','6':'HB_CEXT','7':'HB_RCEXT','4':'GND','8':'+3V3'},B,'Retriggerable monostable: Q high only while PTT_REQ high AND PTT_HB rising edges keep arriving. tw ~ 470 ms.')
R('470k','+3V3','HB_RCEXT'); C('1u','HB_CEXT','HB_RCEXT','timing, X7R'); C('100n','+3V3','GND')
grp('Hardware maximum transmit timer','74HC4060 counts while PTT is on and forces PTT off after about 180 s, even if the firmware hangs.')
NPN('TOT_INV_B','TOT_RST','GND','inverter: counter held in reset while not transmitting'); R('10k','PTT_ON','TOT_INV_B'); R('10k','+3V3','TOT_RST')
add('U','74xx','74HC4060','74HC4060','Package_SO:SOIC-16_3.9x9.9mm_P1.27mm',{'16':'+3V3','8':'GND','12':'TOT_RST','11':'TOT_OSC_IN','10':'TOT_OSC_RT','9':'TOT_OSC_CT','3':'TOT_EXPIRED','1':None,'2':None,'4':None,'5':None,'6':None,'7':None,'13':None,'14':None,'15':None},B,'Hardware max transmit timer: ~45 Hz RC osc, Q14 high after ~180 s, latched by D to pin 11')
R('100k','TOT_OSC_RT','TOT_OSC_CT_R','Rt'); C('100n','TOT_OSC_CT','TOT_OSC_CT_R','Ct  (f=1/(2.2RtCt)=45 Hz)')
R('1M','TOT_OSC_IN','TOT_OSC_CT_R','Rs')
DIODE('TOT_EXPIRED','TOT_OSC_IN','1N4148W','latches Q14 high by stopping oscillator')
C('100n','+3V3','GND')
NPN('TOT_KILL_B','PTT_GATE','GND','pulls PTT gate low when timer expires'); R('10k','TOT_EXPIRED','TOT_KILL_B')
# CTCSS encode output
grp('CTCSS encode control',"Open-drain output to switch the radio's tone encoder.")
NMOS('CTCSS_ENC','DB9_CTCSS_ENC','GND','2N7002','CTCSS encode control, open drain active low'); R('100k','CTCSS_ENC','GND')
# RX audio input select
B='Radio RX audio: input select + buffer'
for src,x in [('DB9_RX','MUX_X0'),('DIN_RX9600','MUX_X1'),('DIN_RX1200','MUX_X2')]:
    grp(f'{src} input pad and coupling','Series pad (0R fitted; add the DNP resistor to make a divider for hot sources), DC block, and bias to mid-rail.')
    R('2.2k',src,src+'_A','RF/ESD filter with 1 nF; divider top for hot sources'); C('1n',src+'_A','GND','RF filter ~70 kHz'); R('10k',src+'_A','GND','divider bottom',dnp=True)
    C('1u',src+'_A',x,'coupling, 0.16 Hz: passes CTCSS, settles fast'); R('1M',x,'MUX_VREF','bias')
grp('RX source selector','74HC4052 picks DB9 RX, DIN 9600 or DIN 1200 under firmware control.')
add('U','Analog_Switch','CD4052B','74HC4052PW','Package_SO:TSSOP-16_4.4x5mm_P0.65mm',{'12':'MUX_X0','14':'MUX_X1','15':'MUX_X2','11':'MUX_X3','13':'RX_MUX_OUT','1':'GND','5':'GND','2':'GND','4':'GND','3':None,'10':'RX_SEL_A','9':'RX_SEL_B','6':'GND','7':'GND','8':'GND','16':'+3.3VA'},B,'BA=00 DB9 RX, 01 DIN pin 4, 10 DIN pin 5, 11 SA818/DRA818 module (or mute when not fitted). Runs on 3.3 V so ESP32 logic levels are valid.')
C('100n','+3.3VA','GND')
R('10k','+3.3VA','MUX_VREF'); R('10k','MUX_VREF','GND'); C('10u','MUX_VREF','GND')
grp('RX buffer and preamp op-amp','Unit A buffers radio RX audio with jumper-selected gain (x1 / x4 / x10).')
add('U','Amplifier_Operational','LMV358','LMV358IDR','Package_SO:SOIC-8_3.9x4.9mm_P1.27mm',{'3':'RX_MUX_OUT','2':'RX_INN','1':'RX_AMP_OUT','5':'MIC_INP','6':'MIC_INN','7':'MIC_AMP_OUT','4':'GND','8':'+5VA'},B,'Unit A = radio RX buffer, unit B = speaker-mic preamp')
C('100n','+5VA','GND')
R('30k','RX_AMP_OUT','RX_INN','Rf'); C('1n','RX_AMP_OUT','RX_INN','LPF ~5 kHz')
R('10k','RX_INN','RX_GAIN_X4','Rg x4'); R('3.3k','RX_INN','RX_GAIN_X10','Rg x10')
add('J','Connector_Generic','Conn_01x03','RX GAIN','Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical',{'1':'RX_GAIN_X4','2':'RX_GAIN_C','3':'RX_GAIN_X10'},B,'Jumper 1-2 = x4 (+12 dB), 2-3 = x10 (+20 dB), open = x1')
C('10u','RX_GAIN_C','GND','gain-leg return to ground, ~5 Hz at x10')
grp('RX to ADC','')
R('100','RX_AMP_OUT','RX_AMP_R'); C('10u','RX_AMP_R','ADC_INL'); C('1n','ADC_INL','GND','anti-alias / RF')

# ---------------- SPEAKER MIC ----------------
B='Speaker mic (Kenwood K1) and preamp'
grp('Kenwood K1 speaker-mic jacks','3.5 mm = mic + PTT, 2.5 mm = speaker. Front panel.')
add('J','Connector_Audio','AudioJack3','K1 MIC 3.5 mm','Connector_Audio:Jack_3.5mm_CUI_SJ1-3523N_Horizontal',{'T':'KMIC_TIP','R':'KMIC_MIC','S':'KMIC_SLEEVE'},B,'Tip = +V from radio (unused), Ring = mic+, Sleeve = mic return / PTT. Front panel.')
add('J','Connector_Audio','AudioJack3','K1 SPK 2.5 mm','allstar:Jack_2.5mm_Horizontal_TBD',{'T':'K1_SPK','R':None,'S':'GND'},B,'Tip = speaker, Ring = programming data (NC), Sleeve = ground. 11 mm from 3.5 mm jack centre - measure a real mic. Footprint at layout.')
grp('Mic bias and PTT sense','Electret bias from 3.3 V. PTT is sensed on the sleeve and as a DC shift on the mic line.')
SJ('KMIC_TIP','+3V3',False,'DNP: only if a mic needs +V on tip')
R('1k','+3.3VA','MIC_BIAS_F','electret bias from 3.3 V keeps mic and sleeve lines within ESP32 pin limits'); C('22u','MIC_BIAS_F','GND'); R('2.2k','MIC_BIAS_F','KMIC_MIC','electret bias')
R('10k','+3V3','KMIC_SLEEVE','sleeve pull-up; PTT pulls it to ground'); R('1k','KMIC_SLEEVE','KMIC_PTT_SENSE'); C('100n','KMIC_PTT_SENSE','GND')
R('100k','KMIC_MIC','KMIC_MIC_SENSE','DC sense for resistor-style PTT'); C('100n','KMIC_MIC_SENSE','GND')
C('100p','KMIC_MIC','GND'); C('100p','KMIC_SLEEVE','GND')
grp('Front-jack ESD and RF','Bidirectional ESD diodes (audio swings both ways around ground) plus a ferrite and RF caps on the speaker line.')
for n in ['KMIC_MIC','KMIC_SLEEVE','K1_SPK']: add('D','Device','D_TVS','ESD9B5.0','Diode_SMD:D_SOD-923',{'1':'GND','2':n},B,'bidirectional 5 V ESD, front-panel jack')
FB('SPK_OUT','K1_SPK','RF choke to the K1 speaker'); C('100p','K1_SPK','GND'); C('1n','SPK_OUT','GND','RF')
grp('Mic preamp (30 dB)','Uses LMV358 unit B (on the RX audio sheet). Band-limited 150 Hz - 3.4 kHz.')
C('1u','KMIC_MIC','MIC_CPL','coupling'); R('1k','MIC_CPL','MIC_INP','ESD/RF series'); C('100p','MIC_INP','GND','RF'); R('100k','MIC_INP','MIC_VREF')
R('100k','MIC_AMP_OUT','MIC_INN','Rf, gain 31 (30 dB, simulated)'); C('470p','MIC_AMP_OUT','MIC_INN','LPF 3.4 kHz')
R('3.3k','MIC_INN','MIC_RG'); C('1u','MIC_RG','MIC_VREF','HPF ~48 Hz; voice high-pass is done in DSP')
R('10k','+5VA','MIC_VREF'); R('10k','MIC_VREF','GND'); C('22u','MIC_VREF','GND')
R('100','MIC_AMP_OUT','MIC_AMP_R'); C('10u','MIC_AMP_R','ADC_INR'); C('1n','ADC_INR','GND','anti-alias / RF')

# ---------------- TX AUDIO ----------------
B='Radio TX audio'
grp('TX level and pad','Solder jumpers select full level or a 30 dB pad for mic-level radio inputs.')
C('10u','DAC_OUTL','TX_A','DC block')
SJ('TX_A','TX_B',True,'Bridged = full level. Cut and close JP below for 30 dB pad (mic-level / 1200-baud DATA IN)')
R('10k','TX_A','TX_B','pad series'); SJ('TX_B','TX_PAD_SH',False,'Close for 30 dB pad'); R('330','TX_PAD_SH','GND','pad shunt')
grp('Build-out resistors',"1k to each connector so one shorted cable can't load the other.")
R('1k','TX_B','DB9_TX','build-out'); R('1k','TX_B','DIN_TX','build-out'); C('1n','TX_B','GND','RF')

# ---------------- SPEAKERS ----------------
B='Speaker amplifier (one LM386 for mic speaker + panel speaker)'
grp('LM386 speaker amplifier','Always powered (no supply switch, so no pops). Drives the K1 speaker and the panel speaker; mute digitally.')
R('33k','DAC_OUTR','AMP_IN_A','34:1 pad: DAC full scale -> ~1.2 Vrms out, just under LM386 clipping at 5 V'); R('1k','AMP_IN_A','GND'); C('10u','AMP_IN_A','AMP_IN'); C('1n','AMP_IN','GND','RF')
add('U','Amplifier_Audio','LM386','LM386MX-1','Package_SO:SOIC-8_3.9x4.9mm_P1.27mm',{'3':'AMP_IN','2':'GND','4':'GND','6':'+5V','7':'AMP_BYP','5':'AMP_OUT','1':None,'8':None},B,'Gain 20 (pins 1/8 open). ~0.3 W into 8 ohm at 5 V. Always powered (no switch = no pops); mute with DAC_XSMT / digital mute.')
C('10u','AMP_BYP','GND'); C('10u','+5V','GND'); CP('220u','+5V','GND','LM386 local supply')
R('10','AMP_OUT','AMP_ZOBEL'); C('47n','AMP_ZOBEL','GND','Zobel')
CP('220u','AMP_OUT','SPK_OUT','output coupling, 10V')
grp('Panel speaker switch','Firmware switches the panel speaker on or off (web setting).')
add('J','Connector_Generic','Conn_01x02','PANEL SPEAKER','Connector_JST:JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical',{'1':'SPK_OUT','2':'PANEL_SPK_RTN'},B,'40 mm 8 ohm speaker on top panel')
NMOS('PANEL_SPK_G','PANEL_SPK_RTN','GND','AO3400A','panel speaker on/off'); R('1k','PANEL_SPK_EN','PANEL_SPK_G'); R('100k','PANEL_SPK_G','GND')

# ---------------- ETHERNET ADD-ON ----------------
B='Ethernet add-on (WIZ850io socket)'
grp('WIZ850io / USR-ES1 socket','Optional plug-in W5500 module. Firmware probes VERSIONR=0x04; WiFi is used when no module is fitted.')
add('J','Connector_Generic','Conn_01x06','ETH J1','Connector_PinSocket_2.54mm:PinSocket_1x06_P2.54mm_Vertical',{'1':'GND','2':'GND','3':'ETH_MOSI','4':'ETH_SCLK','5':'ETH_CS','6':'ETH_INT'},B,'WIZ850io J1. Row spacing to J2: measure a real module before layout. Use low-profile sockets (box height).')
add('J','Connector_Generic','Conn_01x06','ETH J2','Connector_PinSocket_2.54mm:PinSocket_1x06_P2.54mm_Vertical',{'1':'GND','2':'+3V3','3':'+3V3','4':None,'5':'ETH_RST','6':'ETH_MISO'},B,'WIZ850io J2. Module draws ~130 mA at 3.3 V.')
grp('Module support','Pull-ups keep the module deselected and out of reset while the ESP32 boots; local bulk cap for the 130 mA load.')
R('10k','+3V3','ETH_CS','deselected at boot'); R('10k','+3V3','ETH_INT','open-drain interrupt'); R('10k','+3V3','ETH_RST','RST on U0TXD (GPIO43): ROM boot log may pulse it, harmless')
C('22u','+3V3','GND','bulk at socket'); C('100n','+3V3','GND')

# ---------------- OPTIONAL SA818 / DRA818 RADIO MODULE ----------------
B='Optional radio module (SA818 / DRA818, 1 W VHF or UHF)'
grp('Module supply','~4.5 V for the module: Schottky drop from +5V keeps the DRA818 under its 4.5 V recommended max. TX step is 0.75 A, so bulk capacitance sits at the pin.')
DIODE('+5V','DRA_VS','SS34','drops 5 V to ~4.6 V, blocks back-feed')
FB('DRA_VS','DRA_VCC','2 A bead: keeps module TX current pulses off the +5V rail',val='600R 2A')
CP('220u','DRA_VCC','GND','TX current reservoir'); C('22u','DRA_VCC','GND'); C('100n','DRA_VCC','GND'); C('100p','DRA_VCC','GND','RF bypass at pin 8')
grp('SA818 / DRA818 module','Optional, hand-soldered (18-pad castellated). Shares the radio-port signals, so leave the mini-DIN unplugged when the module is fitted. Fit a shield can over module and filter.')
add('U','allstar','SA818','SA818S-V / DRA818V','allstar:SA818_TBD',{'1':'DRA_SQ','3':'DRA_AF','5':'DRA_PTT','6':'DRA_PD','7':'DRA_HL','8':'DRA_VCC','9':'GND','10':'GND','12':'DRA_ANT','16':'DRA_RXD','17':'DRA_TXD','18':'DRA_MIC',
 '2':None,'4':None,'11':None,'13':None,'14':None,'15':None},B,'SA818S-V C51897911 (VHF) or SA818S-U; DRA818 from AliExpress. Footprint from the LCSC/EasyEDA model. Hand-solder.')
R('10k','DRA_VCC','DRA_PD','PD high = module on (no internal pull-up per datasheets)')
grp('Control lines','PTT is diode-ORed from the existing PTT_OUT, so the module gets the same heartbeat and 3-minute hardware timer. SQ (active low) feeds the mini-DIN COS buffer through a jumper.')
R('10k','DRA_VCC','DRA_PTT','PTT pull-up: low = transmit'); DIODE('DRA_PTT','PTT_OUT','1N4148W','module keys when PTT_OUT pulls low; blocks external radio voltage'); C('100p','DRA_PTT','GND','RF bypass')
SJ('DRA_SQ','DIN_SQL',False,'Close when the module is fitted (uses the mini-DIN COS channel)'); C('100p','DRA_SQ','GND','RF bypass')
NMOS('DRA_HL_CTL','DRA_HL','GND','2N7002','H/L: on = low power 0.5 W, off (floating) = 1 W. Never drive H/L high.'); R('100k','DRA_HL_CTL','GND','GPIO45 strap must be low at boot')
R('1k','DRA_UART_TX','DRA_RXD','9600 8N1 AT commands; limits back-powering an unpowered module'); R('10k','DRA_UART_TX','GND','GPIO46 strap low at boot'); C('100p','DRA_RXD','GND','RF bypass')
R('1k','DRA_TXD','DRA_UART_RX','module replies to GPIO41. Never route this to GPIO45 (idle-high UART would select 1.8 V flash).'); C('100p','DRA_TXD','GND','RF bypass')
grp('Module audio','RX audio goes to mux input X3 (select code 11). TX audio is taken before the 30 dB pad and divided ~48:1, since the module wants ~10 mV for 2.5 kHz deviation.')
R('1k','DRA_AF','DRA_AF_F','RF filter with 100 pF'); C('100p','DRA_AF_F','GND'); C('10u','DRA_AF_F','MUX_X3','coupling'); R('1M','MUX_X3','MUX_VREF','bias')
R('47k','TX_A','DRA_MIC_A','TX level divider top'); R('1k','DRA_MIC_A','GND','divider bottom (~ -34 dB)'); C('100p','DRA_MIC_A','GND','RF bypass'); C('1u','DRA_MIC_A','DRA_MIC','coupling')
grp('Harmonic low-pass filter, 2 m','7-pole Chebyshev, 0.1 dB ripple, fc 165 MHz, 50 ohm: about -70 dBc at the 2nd harmonic (FCC needs -46 dBc at 1 W). For 70 cm fit 8.2p / 24n / 15p / 27n / 15p / 24n / 8.2p. C0G caps, wire-wound 0603 inductors. Verify on a spectrum analyser.')
C('22p','DRA_ANT','GND','C1, C0G'); add('L','Device','L','68nH','Inductor_SMD:L_0603_1608Metric',{'1':'DRA_ANT','2':'LPF_2'},B,'L2, wire-wound (Murata LQW18AN68NG00D)')
C('39p','LPF_2','GND','C3, C0G'); add('L','Device','L','75nH','Inductor_SMD:L_0603_1608Metric',{'1':'LPF_2','2':'LPF_3'},B,'L4, wire-wound (LQW18AN75N)')
C('39p','LPF_3','GND','C5, C0G'); add('L','Device','L','68nH','Inductor_SMD:L_0603_1608Metric',{'1':'LPF_3','2':'RF_OUT'},B,'L6, wire-wound (Murata LQW18AN68NG00D)')
C('22p','RF_OUT','GND','C7, C0G')
grp('Antenna connector','Edge-launch SMA on the front plate. DNP shunt footprint: fit 1 uH to bleed static off the antenna.')
add('J','Connector','Conn_Coaxial','RADIO ANT (SMA)','Connector_Coaxial:SMA_Samtec_SMA-J-P-X-ST-EM1_EdgeMount',{'1':'RF_OUT','2':'GND'},B,'50 ohm grounded coplanar trace with via fence from module to SMA')
add('L','Device','L','1uH','Inductor_SMD:L_0603_1608Metric',{'1':'RF_OUT','2':'GND'},B,'static bleed (DNP until tested)',dnp=True)
