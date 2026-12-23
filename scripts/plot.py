"""Make vector figures from archived measurements. No network access."""
from pathlib import Path
import csv
import os
import tempfile
from statistics import median

root=Path(__file__).resolve().parents[1]
cache=tempfile.TemporaryDirectory()
os.environ['MPLCONFIGDIR']=cache.name
os.environ['SOURCE_DATE_EPOCH']='0'
import matplotlib
matplotlib.use('Agg')
from matplotlib import pyplot as plt
from matplotlib.ticker import MultipleLocator

plt.rcParams.update({'svg.hashsalt':'pqc-spa', 'font.size':10, 'pdf.fonttype':42,
    'axes.spines.top':False, 'axes.spines.right':False, 'axes.spines.left':False,
    'axes.edgecolor':'#8993a4', 'axes.labelcolor':'#293b54', 'text.color':'#17283f',
    'xtick.color':'#344660','ytick.color':'#344660'})
colors=['#738197','#00796c','#4176b6','#bd5122']
labels=['Full verification','Fixed SIMD row','Secret row','Adaptive']
modes=['full','simd','secret','adaptive']

def read(file):
    with (root/'results'/file).open() as f:
        return list(csv.DictReader(f))

def save(fig,stem):
    dest=root/'figures'
    dest.mkdir(exist_ok=True)
    for ext in ['svg','pdf']:
        fig.savefig(dest/f'{stem}.{ext}',bbox_inches='tight',pad_inches=.12)
    svg=dest/f'{stem}.svg'
    svg.write_text(''.join(line.rstrip()+'\n' for line in svg.read_text().splitlines()))
    plt.close(fig)

fig,axes=plt.subplots(1,2,figsize=(9.5,3.7))
fig.subplots_adjust(left=.17,right=.95,wspace=.19,bottom=.24,top=.78)
fig.text(.015,.96,'UOV gateway throughput by verification policy',size=15,weight='bold')
for ax,arch,label in zip(axes,['arm64','x86_64'],['A   Apple M5  ·  macOS','B   Core Ultra 7  ·  Linux']):
    table={r['mode']:r for r in read(f'processed/{arch}/summary.csv')
           if r['keys']=='100000' and r['distribution']=='spread' and r['workers']=='4'}
    ax.set_title(label,loc='left',fontsize=11,weight='bold',pad=13)
    ax.grid(axis='x',color='#e5e9f0');ax.set_axisbelow(True)
    for i,mode in enumerate(modes):
        v,lo,hi=[float(table[mode][k])/1000 for k in ('pps','min_pps','max_pps')]
        ax.barh(i,v,color=colors[i],height=.52)
        ax.errorbar(v,i,xerr=[[v-lo],[hi-v]],fmt='o',ms=4,color='#17283f',capsize=3)
        ax.text(hi+6,i,f'{v:.1f}',va='center',fontsize=9)
    ax.set_xlim(0,550);ax.xaxis.set_major_locator(MultipleLocator(100))
    ax.set_xlabel('Thousand packets/s')
    ax.set_yticks(range(4),labels if arch=='arm64' else ['']*4)
    ax.tick_params(axis='y',length=0,pad=8);ax.invert_yaxis()
fig.text(.015,.027,'100,000 registered keys   /   4 workers   /   spread traffic   /   bars show medians, whiskers show ranges over 3 runs',size=9)
save(fig,'01-throughput')

fig,ax=plt.subplots(figsize=(9.5,3.6))
fig.subplots_adjust(left=.095,right=.97,bottom=.245,top=.81)
rows=read('raw/x86_64/repeat.csv')
samples={(r['mode'],int(r['rep'])):int(r['pps']) for r in rows if int(r['rep'])>=0}
ratios=[100*(samples['adaptive',i]/samples['simd',i]-1) for i in range(16)]
ax.bar(range(1,17),ratios,color=[colors[3] if x>0 else colors[1] for x in ratios],width=.67)
ax.axhline(0,color='#28374b',lw=1)
ax.grid(axis='y',color='#e5e9f0');ax.set_axisbelow(True)
ax.set_xticks(range(1,17));ax.set_xlabel('Paired round');ax.set_ylabel('Throughput change (%)')
ax.set_title('Adaptive throughput relative to fixed SIMD on x86-64',loc='left',weight='bold',fontsize=14,pad=12)
fig.text(.04,.018,f'Positive favors adaptive   /   {sum(x>0 for x in ratios)} of 16 positive   /   paired median {median(ratios):+.1f}%   /   warm-up excluded',size=9)
save(fig,'02-paired')
