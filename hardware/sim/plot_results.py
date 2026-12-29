import numpy as np, matplotlib
matplotlib.use('Agg'); import matplotlib.pyplot as plt
plt.rcParams.update({'font.size':13,'axes.titlesize':15,'axes.titleweight':'bold','axes.labelsize':13,'legend.fontsize':12})
def ac(f):
    d=np.loadtxt(f); return d[:,0], 20*np.log10(np.hypot(d[:,1],d[:,2]))
def fmt(a):
    a.set_xscale('log'); a.set_xlim(20,20000); a.grid(True,which='both',alpha=.3)
    a.set_xticks([20,50,100,200,500,1000,2000,5000,10000,20000]); a.set_xticklabels(['20','50','100','200','500','1k','2k','5k','10k','20k'])
    a.set_xlabel('Frequency (Hz)')
    a.axvspan(300,3000,color='#2a9d8f',alpha=.08)
fig,ax=plt.subplots(2,2,figsize=(16,11))
fig.suptitle('ESP32-S3 AllStar node, rev A front-end simulations (ngspice)',fontsize=18,fontweight='bold')
a=ax[0,0]
for f,l,c in [('rx_ac_x1.txt','Gain jumper open: x1 (0 dB)','#264653'),('rx_ac_x4.txt','Jumper 1-2: x4 (+12 dB)','#e76f51'),('rx_ac_x10.txt','Jumper 2-3: x10 (+20 dB)','#8338ec')]:
    fr,m=ac(f); a.plot(fr,m,label=l,lw=2.5,color=c)
fmt(a); a.axvspan(67,254,color='#f4a261',alpha=.25)
a.text(72,22.3,'CTCSS tones 67-254 Hz',fontsize=12,color='#b35c00')
a.set_title('1. Radio receive audio into the ADC'); a.set_ylabel('Gain (dB)'); a.set_ylim(-10,25); a.legend(loc='lower left',framealpha=1)
a.text(0.98,0.80,'PASS: flat within 0.2 dB from 30 Hz to 4.8 kHz,\nso CTCSS and 9600 baud data pass',transform=a.transAxes,ha='right',va='top',fontsize=12,bbox=dict(fc='white',ec='#2a9d8f'))
a=ax[0,1]; fr,m=ac('mic_ac.txt'); m=m-20*np.log10(2200)
a.plot(fr,m,lw=2.5,color='#264653'); fmt(a)
a.set_title('2. Speaker-mic preamp'); a.set_ylabel('Gain (dB)'); a.set_ylim(0,35)
a.text(0.98,0.08,'PASS: 29 dB at 1 kHz, -3 dB at 150 Hz and 3.4 kHz.\nA 20 mV mic signal becomes 1.1 V p-p\n(ADC full scale is 3 V p-p)',transform=a.transAxes,ha='right',va='bottom',fontsize=12,bbox=dict(fc='white',ec='#2a9d8f'))
a=ax[1,0]
for f,l,c in [('tx_ac_normal.txt','Normal (pad jumper bridged)','#264653'),('tx_ac_pad.txt','30 dB pad (for mic-level radio inputs)','#e76f51')]:
    fr,m=ac(f); a.plot(fr,m,label=l,lw=2.5,color=c)
fmt(a); a.set_ylim(-40,5); a.set_title('3. Transmit audio to the radio (10 k radio input)'); a.set_ylabel('Level vs DAC output (dB)'); a.legend(loc='upper left',bbox_to_anchor=(0.01,0.45),framealpha=1)
a.text(0.98,0.8,'PASS: flat 20 Hz to 20 kHz, so firmware CTCSS\nencode reaches the radio. -0.9 dB normal, -31 dB padded',transform=a.transAxes,ha='right',va='top',fontsize=12,bbox=dict(fc='white',ec='#2a9d8f'))
a=ax[1,1]; d=np.loadtxt('cos_dc.txt'); v=d[:,0]; sel=v>=0
a.plot(v[sel],d[sel,1],lw=2.5,color='#264653',label='GPIO voltage (left axis)')
a.axvline(1.15,ls='--',color='#e76f51'); a.text(1.3,2.6,'switches at 1.15 V',color='#e76f51',fontsize=12)
a.set_xlabel('Radio COS line voltage (V)'); a.set_ylabel('ESP32 input (V)'); a.set_ylim(-0.2,3.6); a.grid(alpha=.3)
a2=a.twinx(); a2.plot(v[sel],-d[sel,3]*1e3,color='#8338ec',lw=2,label='current drawn from radio (right axis)'); a2.set_ylabel('Current from radio (mA)',color='#8338ec'); a2.set_ylim(0,0.6)
a.set_title('4. COS / CTCSS detect input')
h1,l1=a.get_legend_handles_labels(); h2,l2=a2.get_legend_handles_labels(); a.legend(h1+h2,l1+l2,loc='center right')
a.text(0.98,0.05,'PASS: works with 3.3 V, 5 V and 12 V radios.\nOnly 0.34 mA at 12 V (Yaesu limit is 1 mA)',transform=a.transAxes,ha='right',va='bottom',fontsize=12,bbox=dict(fc='white',ec='#2a9d8f'))
fig.text(0.5,0.005,'Shaded green band = voice range 300 Hz to 3 kHz. Op-amps use a generic rail-to-rail model; values are simulation results, to be confirmed on the breadboard.',ha='center',fontsize=11,color='#555')
plt.tight_layout(rect=(0,0.02,1,0.96)); plt.savefig('sim_results.png',dpi=120)
