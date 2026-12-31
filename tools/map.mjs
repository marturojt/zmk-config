// Run from the repository root with Node 20+. No npm dependencies.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import assert from 'node:assert/strict';

const source = readFileSync('config/corne.keymap','utf8').replace(/\/\/.*|\/\*[\s\S]*?\*\//g,'');
const layers = [...source.matchAll(/(\w+)_layer\s*\{[^{}]*?bindings\s*=\s*<([^>]+)>/g)]
    .map(m => m[2].trim().split(/(?=&)/).map(x => x.trim().replace(/\s+/g,' ')));
assert.equal(layers.length,8);
for (const layer of layers) assert.equal(layer.length,42);
const stacks = [[0],[4,0],[1,0],[5,4,1,0],[2,0],[3,0]];
function key(stack,i) {
    return stack.map(n => layers[n][i]).find(k => k !== '&trans');
}
const labels = {
    '&lt ADJUST ESC':'Esc:ADJ','&mt LCTRL TAB':'Tab:Ctrl','&mt LSHIFT ENTER':'Enter:Shift',
    '&lt LOWER SPACE':'Espacio:NAV','&lt RAISE SPACE':'Espacio:SYM','&mo ADJUST':'ADJ',
    '&mo BT_GUARD':'Borrar BT:5 s','&caps_word':'Caps:Word','&none':'—',
    BSPC:'Borrar',SEMI:';',SQT:"'",LSHFT:'Shift',COMMA:',',DOT:'.',FSLH:'/',LALT:'Option',
    LGUI:'Cmd',RGUI:'Cmd',RALT:'AltGr',ESC:'Esc',LCTRL:'Ctrl',INS:'Insert',HOME:'Inicio',
    PG_UP:'Re Pág',UP:'↑',DEL:'Supr',END:'Fin',PG_DN:'Av Pág',LEFT:'←',DOWN:'↓',RIGHT:'→',
    TILDE:'~',EXCL:'!',AT:'@',HASH:'#',DLLR:'$',PRCNT:'%',CARET:'^',AMPS:'&',ASTRK:'*',
    LPAR:'(',RPAR:')',MINUS:'−',EQUAL:'=',LBKT:'[',RBKT:']',BSLH:'\\',GRAVE:String.fromCharCode(96),
    UNDER:'_',PLUS:'+',LBRC:'{',RBRC:'}',PIPE:'|',C_VOL_DN:'Vol −',C_VOL_UP:'Vol +',C_MUTE:'Silencio',
    'LC(LG(LS(N4)))':'Captura','LG(LS(S))':'Captura','LC(LG(Q))':'Bloquear','LG(L)':'Bloquear',
    'LC(LS(TAB))':'Ctrl +:Shift + Tab','LC(TAB)':'Ctrl + Tab','LG(BSPC)':'Cmd +:Borrar',
    'LC(LG(LEFT))':'Ctrl +:Win + ←','LC(LG(RIGHT))':'Ctrl +:Win + →','LS(DEL)':'Shift +:Supr'
};
function label(binding,win) {
    const k = binding.replace(/^&kp /,'');
    if (k.startsWith('&bt BT_SEL ')) {
        const n = Number(k.split(' ').pop());
        return 'BT '+n+(n===1?':Win':':Mac');
    }
    if (win && /^(L|R)GUI$/.test(k)) return 'Win';
    if (win && k==='LALT') return 'Alt';
    if (/^N\d$/.test(k)) return k[1];
    if (/^([A-Z]|F\d+)$/.test(k)) return k;
    const chord = /^L([AC])\((LEFT|RIGHT|BSPC)\)$/.exec(k);
    if (chord) return (chord[1]==='A'?'Opt':'Ctrl')+' +'+(chord[2]==='BSPC'?':':' ')+labels[chord[2]];
    assert.ok(labels[k], 'Falta la etiqueta de '+k);
    return labels[k];
}
const cards = [
    ['BASE','Mac','ADJ + A   /   BT 0','#00695E','#D2F1E7','BT 2, 3 y 4 también usan esta distribución.'],
    ['BASE','Windows','ADJ + S   /   BT 1','#234DA1','#DCE7FF','El perfil 1 activa WIN al seleccionarlo y al encender el Corne.'],
    ['NAV','Mac','Mantén Espacio izquierdo','#00695E','#D2F1E7','A y S recorren palabras. D borra la anterior. F y G cambian de escritorio.'],
    ['NAV','Windows','Mantén Espacio izquierdo','#234DA1','#DCE7FF','B elimina sin papelera en el Explorador. D borra la palabra anterior.'],
    ['SYM','Símbolos y funciones','Mantén Espacio derecho','#6748A3','#EDE6FF','Símbolos para US QWERTY. Pueden variar según el idioma del sistema.'],
    ['ADJ','Ajustes y volumen','Mantén Esc o el pulgar derecho exterior','#9C451A','#FFE7D5','R captura al portapapeles. T bloquea. ADJ + Tab durante 5 s borra el vínculo.']
];
const ink='#142B3B',white='#FFFFFF',muted='#455E70';
const svg=['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 2440 1572" width="2440" height="1572">',
    '<title>Corne ZMK · Totoro Edition</title>'];
const escape=s=>s.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
function rect(x,y,w,h,c,r=0) {
    svg.push('<rect x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" fill="'+c+'" rx="'+r+'"/>');
}
function text(x,y,s,c,size,bold=true,center=false) {
    svg.push('<text x="'+x+'" y="'+(y+size*.345)+'" font-family="DejaVu Sans, sans-serif" font-size="'+size+
        '" fill="'+c+'" font-weight="'+(bold?700:400)+'" text-anchor="'+(center?'middle':'start')+'">'+escape(s)+'</text>');
}
rect(0,0,2440,1572,'#F1F4F6'); rect(0,0,2440,144,ink);
// Decode the actual I1 portrait on the peripheral, 18 bytes per scanline.
const art=readFileSync('boards/shields/totoro_view/widgets/portraits.h','utf8')
    .split('portrait_map[] = {')[1].split('};')[0].match(/0x[\da-f]{2}/gi).map(Number);
assert.equal(art.length,1224);
let path='';
for(let y=16;y<94;y++)for(let x=0;x<68;x++){
    if((art[x*18+((139-y)>>3)]>>(7-(139-y)%8))&1) path+='M'+x+' '+(y-16)+'h1v1h-1z';
}
svg.push('<path transform="translate(49 21) scale(1.35)" fill="#88E2C6" d="'+path+'"/>');
text(168,51,'Corne   /   Mapa de capas',white,44);
text(170,105,'TOTORO EDITION     •     ZMK     /     42 TECLAS     /     3 × 6 + 3','#B8D5DE',20);
text(1198,43,'Cómo leer el mapa',white,26);
text(1198,83,'Esc, Tab, Enter y espacios muestran el toque arriba y la función sostenida abajo.',white,21,false);
text(1198,116,'El gris indica una función heredada. Borrar equivale a Backspace.','#B8D5DE',20,false);
cards.forEach(([name,title,hint,color,tint,note],q)=>{
    const x=36+(q%2)*1198,y=166+Math.floor(q/2)*454,win=q===1||q===3;
    const held=[[],[],[38],[38],[39],[0,41]][q];
    rect(x,y,1170,436,white,19); rect(x+22,y+17,104,42,color,10);
    text(x+74,y+37,name,white,23,true,true); text(x+145,y+37,title,ink,27);
    text(x+660,y+38,hint,color,20); text(x+26,y+405,note,q===3?'#A12231':muted,19,false);
    for(let i=0;i<42;i++){
        const j=i%12,r=Math.floor(i/12),right=r===3?i>=39:j>=6;
        const col=r===3?(right?i-39:i-33):j%6;
        const xx=x+24+col*89+(right?594:0);
        const yy=y+79+r*72+(r===3?[1,8,21][right?col:5-col]:[21,16,7,0,7,12][right?5-col:col]);
        const binding=key(stacks[q],i),dual=/^&(lt|mt) /.test(binding);
        const gray=q>=2&&layers[q<4?1:q-2][i]==='&trans'&&!(q===3&&layers[5][i]!=='&trans');
        let caption=label(binding,win);
        if(q>=4){
            const alt=label(key(q===4?[4,2,0]:[6,4,3,0],i),true);
            if(alt!==caption) caption=caption.replace('Option','Opt')+'/'+alt;
        }
        const accent=q<2?(i>=36||dual):q<4?[13,14,15,16,17,29,21,22,23,33,34,35].includes(i):
            q===4?/^&kp F\d/.test(binding):[4,5,13,14,15,16,17,23,25,26,27].includes(i);
        const warn=binding==='&mo BT_GUARD'||binding==='&kp LS(DEL)',active=held.includes(i);
        const bg=active?color:warn?'#FFE0E3':gray?'#EDF1F3':accent?tint:'#FAFCFE';
        const fg=active?white:warn?'#A12231':gray?'#566B7A':accent?color:ink;
        rect(xx,yy,83,65,gray?'#E0E6EA':'#CBD6DD',10);rect(xx+1,yy+1,81,61,bg,9);
        const lines=caption.split(':');
        lines.forEach((s,t)=>{
            let sz=s.length===1?30:s.length<=3?22:s.length<=5?18:s.length<=7?15:s.length<=9?13:12;
            if(lines.length>1)sz=Math.min(sz,t&&dual?16:18);
            text(xx+41.5,yy+(lines.length===1?30:t?44:18),s,fg,sz,!gray,true);
        });
    }
});
text(42,1542,'NAV = LOWER     /     SYM = RAISE     /     ADJ = ADJUST',ink,19);
text(1235,1542,'En SYM y ADJ, las teclas de pulgar se leen en orden Mac / Windows.',muted,20,false);
mkdirSync('docs',{recursive:true});
writeFileSync('docs/Corne-ZMK.svg',svg.join('\n')+'\n</svg>\n');
