'use strict';
// Measures interior T-junctions and lost crop area in every delivered island leaf. Read-only.
// Run from the repository root with Node.js:
//   node <this file> selftest
//   node <this file> [repository root] [results file]
// The root (default: the current directory) supplies Engine/Data/Islands, which a sparse worktree lacks.
// Without a results file only the summary is printed. The raw Gaea bake and the exported chunks are read from
// %LOCALAPPDATA%/BrokenEngine/DataPackerCache/BrokenEngineSandbox.
//
// subdivide() and crop() are ports of SubdivideBeachBand.cpp and CropAndRepackMesh. When that code changes, change
// them to match: "port" and "chunk" in the summary count the leaves whose delivered mesh bytes and exported chunk
// vertex and index counts the ports reproduce, and "final" figures are valid only while both count every leaf.
// "stored" figures come from the delivered files alone and need no port.
const fs=require('fs'),path=require('path'),os=require('os');
const {Worker,isMainThread,parentPort,workerData}=require('worker_threads');
const fr=Math.fround;
const ROOT=path.resolve(isMainThread?(process.argv[2]&&process.argv[2]!=='selftest'?process.argv[2]:process.cwd()):workerData.root);
const SRC=ROOT.replace(/\\/g,'/')+'/Engine/Data/Islands';
const CACHEROOT=process.env.LOCALAPPDATA.replace(/\\/g,'/')+'/BrokenEngine/DataPackerCache/BrokenEngineSandbox';
const RAW=CACHEROOT+'/Gaea/Islands';
const SCALE=0.5, MASK=-2.5, FLOOR=-10;

// ---- port of SubdivideBeachBand.cpp (float32 arithmetic) ----
function subdivide(posIn,idxIn,cfg){
  const pos=Array.from(posIn), idx=Array.from(idxIn), n0=idx.length/3;
  const bmin=fr(cfg.bmin),bmax=fr(cfg.bmax),maxEdge=fr(cfg.maxEdge);
  const alive=new Array(n0).fill(1),depth=new Array(n0).fill(0);
  const mids=new Map(),s0=new Map(); // s0: key -> [t0,t1]
  const K=(a,b)=>a<b?a*67108864+b:b*67108864+a;
  const add=(k,t)=>{let s=s0.get(k);if(!s){s0.set(k,[t,-1]);return;}if(s[0]<0)s[0]=t;else if(s[1]<0)s[1]=t;else throw Error('third triangle on edge');};
  const rem=(k,t)=>{const s=s0.get(k);if(s[0]===t)s[0]=-1;if(s[1]===t)s[1]=-1;if(s[0]<0&&s[1]<0)s0.delete(k);};
  const other=(k,t)=>{const s=s0.get(k);return s[0]===t?s[1]:s[0];};
  const elig=(a,b,c)=>{const x=pos[a*3+2],y=pos[b*3+2],z=pos[c*3+2];return Math.min(x,y,z)<=bmax&&Math.max(x,y,z)>=bmin;};
  const l2=(u,v)=>{const dx=fr(pos[v*3]-pos[u*3]),dy=fr(pos[v*3+1]-pos[u*3+1]);return fr(fr(dx*dx)+fr(dy*dy));};
  const longest=(a,b,c)=>fr(Math.sqrt(Math.max(l2(a,b),l2(b,c),l2(c,a))));
  const look=(a,b)=>{const m=mids.get(K(a,b));return m===undefined?-1:m;};
  const mk=(a,b)=>{const k=K(a,b);let m=mids.get(k);if(m!==undefined)return m;m=pos.length/3;
    for(let i=0;i<3;i++)pos.push(fr(0.5*fr(pos[a*3+i]+pos[b*3+i])));mids.set(k,m);return m;};
  const app=(a,b,c,d)=>{const t=idx.length/3;idx.push(a,b,c);alive.push(1);depth.push(d);add(K(a,b),t);add(K(b,c),t);add(K(c,a),t);return t;};
  const kill=t=>{const a=idx[t*3],b=idx[t*3+1],c=idx[t*3+2];rem(K(a,b),t);rem(K(b,c),t);rem(K(c,a),t);alive[t]=0;idx[t*3]=idx[t*3+1]=idx[t*3+2]=-1;};
  for(let i=0;i<n0;i++){const a=idx[i*3],b=idx[i*3+1],c=idx[i*3+2];add(K(a,b),i);add(K(b,c),i);add(K(c,a),i);}
  const q=[];let head=0,cap=0;
  for(let i=0;i<n0;i++){const a=idx[i*3],b=idx[i*3+1],c=idx[i*3+2];if(elig(a,b,c)&&longest(a,b,c)>maxEdge)q.push(i);}
  while(head<q.length){
    const t=q[head++];if(!alive[t])continue;if(depth[t]>=cfg.depth){cap++;continue;}
    const a=idx[t*3],b=idx[t*3+1],c=idx[t*3+2];
    const band=elig(a,b,c)&&longest(a,b,c)>maxEdge;
    let ab=look(a,b),bc=look(b,c),ca=look(c,a);const ex=(ab>=0)+(bc>=0)+(ca>=0);
    if(!band&&!ex)continue;const d=depth[t]+1;
    if(band){
      const nab=other(K(a,b),t),nbc=other(K(b,c),t),nca=other(K(c,a),t);
      if(ab<0)ab=mk(a,b);if(bc<0)bc=mk(b,c);if(ca<0)ca=mk(c,a);kill(t);
      q.push(app(a,ab,ca,d),app(ab,b,bc,d),app(ca,bc,c,d),app(ab,bc,ca,d));
      if(nab>=0)q.push(nab);if(nbc>=0)q.push(nbc);if(nca>=0)q.push(nca);continue;
    }
    kill(t);
    if(ex===1){
      if(ab>=0){app(a,ab,c,d);app(ab,b,c,d);}
      else if(bc>=0){app(a,b,bc,d);app(a,bc,c,d);}
      else{app(a,b,ca,d);app(b,c,ca,d);}
    }else if(ex===2){
      if(ab>=0&&bc>=0){app(ab,b,bc,d);app(a,ab,bc,d);app(a,bc,c,d);}
      else if(bc>=0&&ca>=0){app(bc,c,ca,d);app(b,bc,ca,d);app(a,b,ca,d);}
      else{app(a,ab,ca,d);app(ab,b,ca,d);app(ca,b,c,d);}
    }else{app(a,ab,ca,d);app(ab,b,bc,d);app(ca,bc,c,d);app(ab,bc,ca,d);}
  }
  const out=[];for(let i=0;i<idx.length;i+=3)if(idx[i]>=0)out.push(idx[i],idx[i+1],idx[i+2]);
  return {pos:Float32Array.from(pos),idx:Uint32Array.from(out),cap};
}

// ---- crop port + lost-area measurement ----
function clipArea(p,r){ // p: [[x,y]..] clipped to r={x0,x1,y0,y1}
  const cut=(P,ax,v,s)=>{const o=[];for(let i=0;i<P.length;i++){const A=P[i],B=P[(i+1)%P.length],da=s*(A[ax]-v),db=s*(B[ax]-v);
    if(da>=0)o.push(A);if((da>0&&db<0)||(da<0&&db>0)){const t=da/(da-db);o.push([A[0]+t*(B[0]-A[0]),A[1]+t*(B[1]-A[1])]);}}return o;};
  let P=cut(cut(cut(cut(p,0,r.x0,1),0,r.x1,-1),1,r.y0,1),1,r.y1,-1);
  let s=0;for(let i=0;i<P.length;i++){const A=P[i],B=P[(i+1)%P.length];s+=A[0]*B[1]-B[0]*A[1];}
  return [Math.abs(s)/2,P];
}
function crop(m,r){
  const {pos,idx}=m,nv=pos.length/3,outside=new Uint8Array(nv);
  for(let i=0;i<nv;i++){const x=pos[i*3],y=pos[i*3+1];outside[i]=(x<r.x0||x>r.x1||y<r.y0||y>r.y1)?1:0;}
  const cx=fr(0.5*fr(r.x0+r.x1)),cy=fr(0.5*fr(r.y0+r.y1));
  const remap=new Int32Array(nv).fill(-1),oi=[],op=[],lost=[];let dropped=0;
  for(let i=0;i<idx.length;i+=3){
    const t=[idx[i],idx[i+1],idx[i+2]];
    if(outside[t[0]]&&outside[t[1]]&&outside[t[2]]){
      dropped++;
      const xs=t.map(v=>pos[v*3]),ys=t.map(v=>pos[v*3+1]);
      if(Math.max(...xs)<=r.x0||Math.min(...xs)>=r.x1||Math.max(...ys)<=r.y0||Math.min(...ys)>=r.y1)continue;
      const [a,P]=clipArea(t.map((v,k)=>[xs[k],ys[k]]),r);
      if(a>0)lost.push({area:a,poly:P.map(p=>[p[0]-cx,p[1]-cy]),zmax:Math.max(...t.map(v=>pos[v*3+2]))});
      continue;
    }
    for(const v of t){if(remap[v]<0){remap[v]=op.length/3;op.push(fr(pos[v*3]-cx),fr(pos[v*3+1]-cy),pos[v*3+2]);}oi.push(remap[v]);}
  }
  return {pos:Float32Array.from(op),idx:Uint32Array.from(oi),dropped,lost};
}

// ---- T-junction detector. hx,hy: half extents of the crop rect. zs: list of {name,z(Float array)} ----
function tj(pos,idx,hx,hy,zs){
  const nv=pos.length/3;
  // weld by exact XY
  const wm=new Map(),w=new Int32Array(nv);
  for(let i=0;i<nv;i++){const k=pos[i*3]+','+pos[i*3+1];const g=wm.get(k);if(g===undefined){wm.set(k,i);w[i]=i;}else w[i]=g;}
  const em=new Map();const K=(a,b)=>a<b?a*67108864+b:b*67108864+a;let degen=0;
  for(let i=0;i<idx.length;i+=3){const a=w[idx[i]],b=w[idx[i+1]],c=w[idx[i+2]];
    if(a===b||b===c||c===a){degen++;continue;}
    for(const [u,v] of [[a,b],[b,c],[c,a]]){const k=K(u,v),e=em.get(k);if(e===undefined)em.set(k,u<v?1:2);else em.set(k,e|4);}}
  // boundary edges = used by exactly one triangle
  const be=[],dir=[];for(const [k,e] of em)if(!(e&4)){const lo=Math.floor(k/67108864),hi=k%67108864;be.push(lo,hi);dir.push(e);}
  const bset=new Map();for(let i=0;i<dir.length;i++)bset.set(K(be[i*2],be[i*2+1]),i);
  // spatial hash of all used welded vertices (1 m cells)
  const used=new Uint8Array(nv);for(let i=0;i<idx.length;i++)used[w[idx[i]]]=1;
  const grid=new Map(),C=1,G=(x,y)=>(Math.floor(x/C)+5000)*10007+(Math.floor(y/C)+5000);
  for(let i=0;i<nv;i++)if(used[i]){const k=G(pos[i*3],pos[i*3+1]);const g=grid.get(k);if(g)g.push(i);else grid.set(k,[i]);}
  const matched=new Uint8Array(dir.length),T=[];let interiorVerts=new Set(),borderVerts=new Set();
  const TOL=2e-4;
  for(let e=0;e<dir.length;e++){
    const a=be[e*2],b=be[e*2+1],ax=pos[a*3],ay=pos[a*3+1],dx=pos[b*3]-ax,dy=pos[b*3+1]-ay,L=Math.hypot(dx,dy);
    if(L<=2*TOL)continue;
    const found=[],x0=Math.floor((Math.min(ax,ax+dx)-TOL)/C),x1=Math.floor((Math.max(ax,ax+dx)+TOL)/C),y0=Math.floor((Math.min(ay,ay+dy)-TOL)/C),y1=Math.floor((Math.max(ay,ay+dy)+TOL)/C);
    for(let gx=x0;gx<=x1;gx++)for(let gy=y0;gy<=y1;gy++){const g=grid.get((gx+5000)*10007+gy+5000);if(!g)continue;
      for(const v of g){if(v===a||v===b)continue;const px=pos[v*3]-ax,py=pos[v*3+1]-ay,al=(px*dx+py*dy)/L;
        if(al<=TOL||al>=L-TOL)continue;if(Math.abs(px*dy-py*dx)/L<=TOL)found.push([al/L,v]);}}
    if(!found.length)continue;found.sort((p,q)=>p[0]-q[0]);
    const chain=[a,...found.map(f=>f[1]),b];let ok=0;
    // each sub-edge must be a boundary edge traversed in the opposite sense to the long edge (covered on the far side)
    const cov=[];for(let i=0;i+1<chain.length;i++){const s=bset.get(K(chain[i],chain[i+1]));
      const longFwd=dir[e]===1; let c=false; if(s!==undefined){const fwd=(dir[s]===1)===(chain[i]<chain[i+1]);c=fwd!==longFwd;if(c){matched[s]=1;ok++;}}cov.push(c);}
    if(ok===chain.length-1)matched[e]=1;
    for(let i=0;i<found.length;i++){const [t,v]=found[i],x=pos[v*3],y=pos[v*3+1];
      const inside=Math.abs(x)<hx&&Math.abs(y)<hy;(inside?interiorVerts:borderVerts).add(v);
      const gaps={};for(const s of zs)gaps[s.name]=Math.abs(s.z[v]-(s.z[a]+t*(s.z[b]-s.z[a])));
      T.push({v,x,y,L,inside,full:cov[i]&&cov[i+1],gaps});}
  }
  // unmatched boundary edges with midpoint inside the crop: holes / border
  let holes=0,bInside=0;for(let e=0;e<dir.length;e++){const a=be[e*2],b=be[e*2+1],mx=(pos[a*3]+pos[b*3])/2,my=(pos[a*3+1]+pos[b*3+1])/2;
    if(Math.abs(mx)<hx-1e-3&&Math.abs(my)<hy-1e-3){bInside++;if(!matched[e])holes++;}}
  return {tris:idx.length/3,verts:nv,welded:nv-wm.size,degen,boundary:dir.length,bInside,holes,interiorVerts:interiorVerts.size,borderVerts:borderVerts.size,T};
}
function sampler(h,W,H,wm,hm){return (x,y)=>{
  const cl=(v,a,b)=>Math.min(Math.max(v,a),b);
  const u=cl(fr(0.5+fr(x/wm)),0,1),v=cl(fr(0.5-fr(y/hm)),0,1);
  const X=cl(fr(fr(u*W)-0.5),0,W-1),Y=cl(fr(fr(v*H)-0.5),0,H-1),x0=Math.floor(X),y0=Math.floor(Y),x1=Math.min(x0+1,W-1),y1=Math.min(y0+1,H-1);
  const fx=fr(X-x0),fy=fr(Y-y0),lerp=(a,b,t)=>((a<=0&&b>=0)||(a>=0&&b<=0))?fr(fr(t*b)+fr(fr(1-t)*a)):t===1?b:fr(a+fr(t*fr(b-a)));
  return lerp(lerp(h[y0*W+x0],h[y0*W+x1],fx),lerp(h[y1*W+x0],h[y1*W+x1],fx),fy);};}
const rt=z=>z<MASK?FLOOR:z>0?z*SCALE:z; // Terrain.vert sink + ExportIsland positive scaling
function readBin(f){const b=fs.readFileSync(f);const nv=b.readInt32LE(0),ni=b.readInt32LE(4);const c=new Uint8Array(b).buffer;
  if(b.length!==8+nv*12+ni*4)throw Error('size '+f);
  return {pos:new Float32Array(c,8,nv*3),idx:new Uint32Array(c,8+nv*12,ni),buf:b};}
const same=(a,b)=>Buffer.compare(Buffer.from(a.buffer,a.byteOffset,a.byteLength),Buffer.from(b.buffer,b.byteOffset,b.byteLength))===0;
function gapStats(T,name,filt){const s={n:0,max:0,g05:0,g25:0,g1:0};const best=new Map();
  for(const t of T){if(!t.inside||(filt&&!filt(t)))continue;const g=t.gaps[name];const o=best.get(t.v);if(o===undefined||g>o)best.set(t.v,g);}
  for(const g of best.values()){s.n++;if(g>s.max)s.max=g;if(g>0.05)s.g05++;if(g>0.25)s.g25++;if(g>1)s.g1++;}return s;}
function chunkCounts(rel,W,H){ // find IslandHeader in cached chunk(s): heightmap W,H int32 pair
  const [isl,route,leaf]=rel.split('/');const d=CACHEROOT+'/Islands/'+isl+'/'+route;const r=[];
  if(!fs.existsSync(d))return r;
  for(const f of fs.readdirSync(d)){if(!f.startsWith(leaf+'.')||!f.endsWith('.chunk'))continue;const p=d+'/'+f;const fd=fs.openSync(p,'r');const b=Buffer.alloc(4096);const n=fs.readSync(fd,b,0,4096,0);fs.closeSync(fd);
    for(let o=0;o+36<=n;o+=4)if(b.readInt32LE(o)===W&&b.readInt32LE(o+4)===H){r.push([b.readInt32LE(o+20),b.readInt32LE(o+24),f]);break;}}
  return r;}

function route(rel){
  const out=[],rd=RAW+'/'+rel,g=JSON.parse(fs.readFileSync(rd+'/Mesh.gltf','utf8'));
  const bin=fs.readFileSync(rd+'/Mesh.bin'),pr=g.meshes[0].primitives[0],A=g.accessors[pr.attributes.POSITION],I=g.accessors[pr.indices];
  const vA=g.bufferViews[A.bufferView],vI=g.bufferViews[I.bufferView],st=vA.byteStride||12,oA=(vA.byteOffset||0)+(A.byteOffset||0),oI=(vI.byteOffset||0)+(I.byteOffset||0);
  if(I.componentType!==5125)throw Error('index type');
  let sea=fr(0.1);const nodes=JSON.parse(fs.readFileSync(rd+'/PatchedArchetype.terrain','utf8').replace(/^\uFEFF/,'')).Assets.$values[0].Terrain.Nodes;
  for(const k in nodes){const n=nodes[k];if(n&&n.$type&&n.$type.startsWith('QuadSpinner.Gaea.Nodes.Sea')){sea=fr(n.Level??0.1);break;}}
  const pos=new Float32Array(A.count*3),idx=new Uint32Array(I.count);
  const leaves=fs.readdirSync(SRC+'/'+rel).filter(d=>/^\d+$/.test(d)).sort((a,b)=>a-b);
  const d0=JSON.parse(fs.readFileSync(`${SRC}/${rel}/${leaves[0]}/BakedDimensions.json`)),off=fr(sea*fr(d0.elevationMeters));
  for(let i=0;i<A.count;i++){const o=oA+i*st;pos[i*3]=bin.readFloatLE(o);pos[i*3+1]=-bin.readFloatLE(o+8);pos[i*3+2]=fr(bin.readFloatLE(o+4)-off);}
  for(let i=0;i<I.count;i++)idx[i]=bin.readUInt32LE(oI+i*4);
  const rawT=tj(pos,idx,200,200,[]);
  const sub=subdivide(pos,idx,{bmin:-0.25,bmax:0.5,maxEdge:1,depth:12});
  const sum={route:rel,sea,off,raw:{tris:rawT.tris,intT:rawT.interiorVerts,holes:rawT.holes,boundary:rawT.boundary},cap1:sub.cap,leaves:out};
  for(const l of leaves){
    const dir=`${SRC}/${rel}/${l}`,d=JSON.parse(fs.readFileSync(dir+'/BakedDimensions.json')),fp=d.widthMeters*d.fullTexturePixels/d.cropWidth,pm=fp/d.fullTexturePixels;
    const r={x0:fr(d.cropX*pm-0.5*fp),x1:fr((d.cropX+d.cropWidth)*pm-0.5*fp),y1:fr(0.5*fp-d.cropY*pm),y0:fr(0.5*fp-(d.cropY+d.cropHeight)*pm)};
    const stored=readBin(dir+'/MeshProcessed.bin'),mine=crop(sub,r);
    const cb=fs.readFileSync(`${rd}/${l}/MeshProcessed.bin`),W=d.cropWidth/4,H=d.cropHeight/4;
    const eb=fs.readFileSync(dir+'/Elevation.r32'),h=new Float32Array(new Uint8Array(eb).buffer);if(h.length!==W*H)throw Error('elev');
    const S=sampler(h,W,H,fr(d.widthMeters),fr(d.heightMeters)),hx=d.widthMeters/2,hy=d.heightMeters/2;
    const zc=m=>{const n=m.pos.length/3,a=new Float32Array(n);for(let i=0;i<n;i++)a[i]=S(m.pos[i*3],m.pos[i*3+1]);return a;};
    const nS=stored.pos.length/3,zS=new Float32Array(nS);for(let i=0;i<nS;i++)zS[i]=stored.pos[i*3+2];
    const hS=zc(stored),t1=tj(stored.pos,stored.idx,hx,hy,[{name:'stored',z:zS},{name:'height',z:hS}]);
    let storedCov=0,storedDisjoint=0;for(let i=0;i<stored.idx.length;i+=3){const p=[0,1,2].map(k=>[stored.pos[stored.idx[i+k]*3],stored.pos[stored.idx[i+k]*3+1]]);
      storedCov+=clipArea(p,{x0:-hx,x1:hx,y0:-hy,y1:hy})[0];if(!clipArea(p,{x0:-hx-1e-3,x1:hx+1e-3,y0:-hy-1e-3,y1:hy+1e-3})[1].length)storedDisjoint++;}
    const p2=new Float32Array(stored.pos);for(let i=0;i<nS;i++)p2[i*3+2]=hS[i];
    const fin=subdivide(p2,stored.idx,{bmin:-2.75,bmax:0.5,maxEdge:1.5,depth:8});
    const hF=zc(fin),t2=tj(fin.pos,fin.idx,hx,hy,[{name:'height',z:hF},{name:'runtime',z:hF.map(rt)}]);
    // coverage cross-check on final mesh
    let cov=0;const F=fin.pos;for(let i=0;i<fin.idx.length;i+=3){const p=[0,1,2].map(k=>[F[fin.idx[i+k]*3],F[fin.idx[i+k]*3+1]]);cov+=clipArea(p,{x0:-hx,x1:hx,y0:-hy,y1:hy})[0];}
    const lost=mine.lost.filter(a=>a.area>1e-6);let lm=-1e9;for(const q of lost){q.h=-1e9;for(const p of q.poly)q.h=Math.max(q.h,S(p[0],p[1]));
      let cx=0,cy=0;for(const p of q.poly){cx+=p[0]/q.poly.length;cy+=p[1]/q.poly.length;}q.c=[cx,cy];q.h=Math.max(q.h,S(cx,cy));lm=Math.max(lm,q.h);}
    const hts=new Map(t2.T.map(t=>[t.v,hF[t.v]]));
    const worst=t2.T.filter(t=>t.inside).sort((a,b)=>b.gaps.runtime-a.gaps.runtime).slice(0,3).map(t=>({x:t.x,y:t.y,h:hF[t.v],L:t.L,g:t.gaps}));
    const lite=t=>({tris:t.tris,verts:t.verts,degen:t.degen,welded:t.welded,boundary:t.boundary,bInside:t.bInside,holes:t.holes,intT:t.interiorVerts,borderT:t.borderVerts,full:new Set(t.T.filter(q=>q.inside&&q.full).map(q=>q.v)).size});
    out.push({leaf:rel+'/'+l,hx,hy,portMatches:same(mine.pos,stored.pos)&&same(mine.idx,stored.idx),cacheMatches:Buffer.compare(cb,stored.buf)===0,
      stored:lite(t1),storedGapZ:gapStats(t1.T,'stored'),storedGapH:gapStats(t1.T,'height'),
      final:lite(t2),cap2:fin.cap,finalGapH:gapStats(t2.T,'height'),finalRT:gapStats(t2.T,'runtime'),
      rtLand:gapStats(t2.T,'runtime',t=>hF[t.v]>0),rtShallow:gapStats(t2.T,'runtime',t=>hF[t.v]<=0&&hF[t.v]>=MASK),rtDeep:gapStats(t2.T,'runtime',t=>hF[t.v]<MASK),worst,
      chunk:chunkCounts(rel+'/'+l,W,H),uncovered:4*hx*hy-cov,storedUncovered:4*hx*hy-storedCov,storedDisjoint,dropped:mine.dropped,lostN:lost.length,lostMax:lost.reduce((a,q)=>Math.max(a,q.area),0),lostSum:lost.reduce((a,q)=>a+q.area,0),lostMaxHeight:lost.length?lm:null,
      lost:lost.map(q=>({a:q.area,c:q.c,h:q.h,zmax:q.zmax}))});
  }
  return sum;
}

function selftest(){
  const eq=(n,a,b)=>{const ok=Math.abs(a-b)<1e-5;console.log((ok?'ok   ':'FAIL ')+n+' got '+a+' want '+b);if(!ok)process.exitCode=1;};
  // Square split along AB (0,0)-(4,0): lower triangle whole, upper side split at (1,0) with height 0.3 off the edge line => one T, gap 0.3
  const P=Float32Array.from([0,0,0, 4,0,4, 2,-3,0, 1,0,1.3, 2,3,0]),I=Uint32Array.from([0,2,1, 0,3,4, 3,1,4]);
  const z=[0,4,0,1.3,0];const a=tj(P,I,10,10,[{name:'z',z}]);
  eq('T vertices',a.interiorVerts,1);eq('T fully covered',+a.T[0].full,1);eq('T gap',a.T[0].gaps.z,0.3);eq('border T',a.borderVerts,0);
  const b=tj(P,Uint32Array.from([0,2,3, 3,2,1, 0,3,4, 3,1,4]),10,10,[{name:'z',z}]);eq('conforming mesh T',b.interiorVerts,0);
  const c=tj(P,I,10,0,[{name:'z',z}]);eq('T on border counted as border',c.borderVerts,1);eq('T on border not interior',c.interiorVerts,0);
  // Corner triangle: crop [0,10]^2; (-1,2),(2,-1),(-1,-1) overlaps by triangle (0,0),(1,0),(0,1) = 0.5. Also one disjoint, one kept.
  const M={pos:Float32Array.from([-1,2,0, 2,-1,0, -1,-1,0, -5,-5,0, -4,-5,0, -5,-4,0, 5,5,0, 6,5,0, 5,6,0]),idx:Uint32Array.from([0,1,2,3,4,5,6,7,8])};
  const k=crop(M,{x0:0,x1:10,y0:0,y1:10});eq('dropped',k.dropped,2);eq('kept',k.idx.length/3,1);eq('lost count',k.lost.length,1);eq('lost area',k.lost[0].area,0.5);
  // Two-triangle scenario for the subdivider: AB=4 m, A,B z .75; opposite z 0 and .75
  const N=subdivide([0,0,.75, 4,0,.75, 2,3,0, 2,-3,.75],[0,1,2, 1,0,3],{bmin:-.25,bmax:.5,maxEdge:1,depth:12});
  const n=tj(N.pos,N.idx,10,10,[]);console.log('two-triangle case through ported subdivider: tris',N.idx.length/3,'interior T vertices',n.interiorVerts,'depth cap hits',N.cap);
}

function summarize(R){
  const f=(x,n=3)=>x==null?'-':(+x).toFixed(n),L=R.flatMap(r=>r.leaves||[]);
  const S=fn=>L.reduce((a,l)=>a+fn(l),0),M=fn=>L.reduce((a,l)=>Math.max(a,fn(l)),-Infinity),ok=l=>l.chunk.some(c=>c[0]===l.final.verts&&c[1]===l.final.tris*3);
  for(const r of R)if(r.raw)console.log('raw',r.route,'triangles',r.raw.tris,'interiorT',r.raw.intT,'depthCap',r.cap1);
  for(const l of L)console.log(l.leaf,'| port',+l.portMatches,'chunk',+ok(l),'| stored tris',l.stored.tris,'T',l.stored.intT,'openEdges',l.stored.holes,'uncovered',f(l.storedUncovered),'disjoint',l.storedDisjoint,
    '| final tris',l.final.tris,'T',l.final.intT,'openEdges',l.final.holes,'depthCap',l.cap2,'gap',f(l.finalGapH.max),'runtimeGap',f(l.finalRT.max),'uncovered',f(l.uncovered));
  console.log('TOTAL leaves',L.length,'port',S(l=>+l.portMatches),'chunk',S(l=>+ok(l)));
  for(const k of ['stored','final'])console.log(k,'tris',S(l=>l[k].tris),'interiorT',S(l=>l[k].intT),'leavesWithT',L.filter(l=>l[k].intT).length,'borderT',S(l=>l[k].borderT),'openEdges',S(l=>l[k].holes),'degenerate',S(l=>l[k].degen));
  console.log('stored uncovered max',f(M(l=>l.storedUncovered)),'sum',f(S(l=>l.storedUncovered)),'disjoint kept',S(l=>l.storedDisjoint));
  for(const k of ['finalGapH','finalRT'])console.log(k,'vertices',S(l=>l[k].n),'max',f(M(l=>l[k].max),4),'over 0.05 m',S(l=>l[k].g05),'over 0.25 m',S(l=>l[k].g25));
  console.log('lost triangles',S(l=>l.lostN),'leaves',L.filter(l=>l.lostN).length,'max area',f(M(l=>l.lostMax),2),'sum',f(S(l=>l.lostSum),2),'max height',f(L.reduce((a,l)=>l.lostMaxHeight==null?a:Math.max(a,l.lostMaxHeight),-Infinity),2),'second-pass depth cap',S(l=>l.cap2));
}

if(!isMainThread){for(const r of workerData.routes){try{parentPort.postMessage(route(r));}catch(e){parentPort.postMessage({route:r,error:e.stack});}}}
else if(process.argv[2]==='selftest')selftest();
else{
  const t0=Date.now(),R=[];for(const i of fs.readdirSync(SRC))if(/^\d+$/.test(i))for(const r of fs.readdirSync(SRC+'/'+i))if(/^\d+x\d+$/.test(r))R.push(i+'/'+r);
  let cap=Math.min(R.length,Math.floor(os.cpus().length/2)),res=[],q=R.slice(),run=0;
  const next=()=>{while(run<cap&&q.length){const r=q.shift();run++;const w=new Worker(__filename,{workerData:{root:ROOT,routes:[r]},resourceLimits:{maxOldGenerationSizeMb:4096}});
    w.on('message',m=>res.push(m));w.on('error',e=>res.push({route:r,error:String(e)}));w.on('exit',()=>{run--;q.length||run?next():done();});}};
  const done=()=>{res.sort((a,b)=>a.route<b.route?-1:1);if(process.argv[3])fs.writeFileSync(process.argv[3],JSON.stringify(res)+'\n');summarize(res);if(res.some(r=>r.error))process.exitCode=1;console.log('routes',res.length,'errors',res.filter(r=>r.error).map(r=>r.route+r.error),'workers',cap,'seconds',(Date.now()-t0)/1000);};
  next();
}
