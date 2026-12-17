'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {analyze,legacy,timeline,csv} = require('./analyze.cjs');
const {unpack,thermal,sampleClock} = require('./capture.cjs');
const {compare} = require('./compare.cjs');
const {layout} = require('./growth.cjs');
const base = {seconds:-1,scene:'game',fps:60,scale:80,preferred:80060,automatic:'0',phase:'Lv1',target:'1872x864'};
test('clock check uses the midpoint of the fastest ADB sample',()=>{
    const ticks=[0n,340n,400n,440n,500n,620n];
    const epochs=[100,101,102];
    assert.deepEqual(sampleClock(()=>epochs.shift(),()=>ticks.shift()),{epoch:101,tick:420n,roundTrip:40n});
});
function series(n) {
    return Array.from({length:n+1},(_,i)=>({id:'19',ns:1000000000n+BigInt(i)*20000000n,poll:i*.02}));
}
test('19: transition into 60%/30 splits both complete windows and the tail',()=>{
    const events = timeline([
        '12-10 14:25:04.107 STAGE10 frame screen=8 world=1',
        '12-10 14:24:52.675 STAGE10 graphics settings scale=80 fps=60 preferred=80060 thermal=0',
        '12-10 14:40:35.137 STAGE10 graphics settings scale=60 fps=30 preferred=80060 thermal=3'
    ],Date.parse('2026-12-10T05:25:04.675Z')/1000);
    assert.equal(events[2].seconds,930.462);
    const rows = series(2000).map(r=>({...r,poll:r.poll+928}));
    const result = analyze(rows,events,970);
    assert.deepEqual(result.windows.map(w=>w.fps),[30,30,30]);
    assert.equal(result.tails[0].scale,80);
    assert(result.windows[0].start>930.462);
    assert(result.excluded.some(e=>e.reason==='transition'));
});
test('only continuous 10s count, retain long frame and count consecutive delays',()=>{
    const rows=series(510);
    for (const row of rows.slice(10)) {row.ns+=300000000n;row.poll+=.3;}
    const result=analyze(rows,[base],11);
    assert.equal(result.windows[0].max,320);
    assert.equal(result.windows[0].longest,1);
    assert.equal(result.windows[0].actualFps,48.5);
    assert.equal(result.tails.length,1);
});
test('scene, setting toggle, surface, session and reversed time never join',()=>{
    const rows=series(1200);
    for (const row of rows.slice(300)) row.id='new';
    rows[700].ns=rows[699].ns;
    rows[701].ns=rows[698].ns;
    const result=analyze(rows,[base,{seconds:8,scene:'menu'},{seconds:9,scene:'game'},
        {seconds:12,automatic:'1'},{seconds:17,session:2}],24);
    assert.equal(result.windows.length,0);
    for (const reason of ['duplicate','reverse','window-or-surface','non-game','transition']) {
        assert(result.excluded.some(e=>e.reason===reason));
    }
});
test('ring continuity uses overlap, not delay',()=>{
    const poll=(i,times)=>({id:1,poll:i,raw:times.map(t=>'1 '+t+' 1').join('\n')});
    const {rows,issues}=unpack([poll(1,[1,2]),poll(2,[2,3]),poll(3,[5,6])]);
    assert.deepEqual(rows.map(r=>r.ns),[1n,2n,3n,5n,6n]);
    assert.equal(issues.length,1);
    assert.equal(rows[3].gap,'no-overlap');
    assert.throws(()=>csv(['bad header']));
});
test('API 28 missing thermal status is not NONE',()=>{
    assert.deepEqual(thermal('temperature: 321\nUSB powered: true'),
        {battery:32.1,status:null,charging:true,level:null,ap:null,skin:null});
});
test('compare rejects incompatible settings and profiled capture',()=>{
    const run={meta:{complete:true,engine:'cpp',scenario:'spawn',config:{profiler:'off'}},
        ...analyze(series(600),[base],12)};
    assert.equal(compare(run,run).pairs[0].left.actualFps,50);
    assert.throws(()=>compare(run,{...run,windows:[{...run.windows[0],automatic:'1'}]}));
    assert.throws(()=>compare(run,{...run,windows:[{...run.windows[0],target:'1404x648'}]}));
    assert.throws(()=>compare(run,{...run,meta:{...run.meta,config:{profiler:'on'}}}));
});
test('stick location scales with game layout',()=>{
    const p=layout('canvas=2340x1080:306.5,144.0,1664.0,936.0 player=-104.8,-18.4,-52.7 safe=81.0,0.0,2259.0,1080.0');
    assert.deepEqual([p.cx,p.cy,p.radius],[347,846,65]);
});
if (process.env.GROWTH_DIR) test('original Dec 10 log and display CSV',()=>{
    const result=legacy(process.env.GROWTH_DIR);
    const after=result.windows.filter(w=>w.id==='19');
    assert.equal(after.length,2);
    assert(after.every(w=>w.start>930.462 && w.fps===30 && w.scale===60));
    assert(result.tails.some(w=>w.id==='19' && w.fps===60));
    assert(!result.windows.some(w=>w.start<930.462 && w.start+w.seconds>930.462));
});
