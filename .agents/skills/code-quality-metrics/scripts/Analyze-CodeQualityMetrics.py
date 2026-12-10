#!/usr/bin/env python3
"""Copy-only deterministic adapter for the provisioned scb-check analyzer."""
from __future__ import annotations

import argparse, hashlib, json, math, os, re, stat, subprocess, sys, tempfile
from collections import Counter, defaultdict
from pathlib import Path, PurePosixPath
from typing import Any, Iterable
from normalize_code_quality_metrics_cpp import normalize_cpp_bytes_with_kinds, _directive_at, _lex_kinds

SCHEMA="broken-engine-code-quality-metrics/v6"; TARGETS_SCHEMA="broken-engine-code-quality-targets/v1"; PROFILE="BrokenEngineExtended"
EXCLUDED={"ThirdParty",".agents",".claude","Temp"}; REASONS=("baseline-inapplicable","context-change","current-inapplicable","membership-change","parse-status-change")
RENAME_SIMILARITY=50
MAX_ANALYZER_SOURCE_ENTRIES=1024; MAX_ANALYZER_SOURCE_BYTES=1024*1024
POINTER_LISTS=("longLowComplexityFunctions","deepNestingFunctions","sameNameForwarderFunctions","uncalledFunctions","highParamCountFunctions")
PARAM_NODES={"parameter_declaration","optional_parameter_declaration","variadic_parameter_declaration"}
LEVEL_NODES={"if_statement","for_statement","for_range_loop","while_statement","do_statement","switch_statement","try_statement","lambda_expression"}
CALLEE_FIELDS={"field_expression":"field","qualified_identifier":"name","template_function":"name"}
ENTRY_POINTS={"main","wmain","WinMain","wWinMain"}; IDENTIFIER=re.compile(rb"\b[A-Za-z_]\w*")

class MetricsError(RuntimeError): pass
class TargetMetricFailure(MetricsError):
 def __init__(self,code:str,message:str,failures:list[dict[str,Any]]):
  super().__init__(message);self.code=code;self.message=message;self.failures=failures
def fail(s:str)->None: raise MetricsError(s)
def digest(b:bytes)->str:return hashlib.sha256(b).hexdigest()
def run(root:Path,*a:str)->bytes:
 r=subprocess.run(["git","-C",str(root),*a],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
 if r.returncode: fail(r.stderr.decode("utf-8","replace").strip() or "git failed")
 return r.stdout
def canon(s:str)->str:
 if not isinstance(s,str) or not s or "\\" in s or s.startswith("/"): fail("path must be canonical relative POSIX")
 p=PurePosixPath(s)
 if any(x in {"",".",".."} for x in p.parts): fail("path must be canonical relative POSIX")
 return "/".join(p.parts)
def pure_glsl_header(p:str)->bool:
 if Path(p).suffix.lower()!=".h":return False
 parts=PurePosixPath(p).parts
 return any(parts[index:index+2]==("Data","Shaders") for index in range(len(parts)-1)) and parts[-1] not in {"ShaderLayouts.h","ShaderLayoutsBase.h"}
def supported(p:str)->bool:
 return p.split("/",1)[0] not in EXCLUDED and Path(p).suffix.lower() in {".c++",".cc",".cpp",".cxx",".h",".hh",".hpp",".hxx"} and not pure_glsl_header(p)
def check_components(root:Path,p:Path,require_file:bool)->None:
 try: p.relative_to(root)
 except ValueError: fail("path escapes repository")
 current=root
 for part in p.relative_to(root).parts:
  current=current/part
  if current.exists() and (current.is_symlink() or getattr(current.lstat(),"st_file_attributes",0)&0x400): fail("reparse path is not allowed")
 if require_file and (not p.is_file()): fail("path is not an ordinary file")
def validate_analyzer_source(root:Path,raw:Any)->Path:
 if not isinstance(raw,str) or not raw or not Path(raw).is_absolute(): fail("analyzer source must be an absolute path")
 source=Path(os.path.abspath(raw))
 if raw.casefold()!=str(source).casefold(): fail("analyzer source must be lexically canonical")
 cache=root/"Temp"/"CodeQualityMetrics"
 try: relative=source.relative_to(cache)
 except ValueError: fail("analyzer source must be beneath Temp/CodeQualityMetrics")
 if len(relative.parts)!=3 or relative.parts[1:]!=("source","src") or not re.fullmatch(r"m-[0-9a-f]{8}",relative.parts[0]): fail("analyzer source has an invalid materialization path")
 check_components(root,source,False)
 if not source.is_dir(): fail("analyzer source must be an ordinary directory")
 entries=0; total_bytes=0; pending=[source]
 while pending:
  with os.scandir(pending.pop()) as scan:
   for entry in scan:
    entries+=1
    if entries>MAX_ANALYZER_SOURCE_ENTRIES: fail("analyzer source exceeds the trusted entry bound")
    info=entry.stat(follow_symlinks=False)
    if entry.is_symlink() or getattr(info,"st_file_attributes",0)&0x400: fail("analyzer source contains a reparse path")
    if stat.S_ISDIR(info.st_mode): pending.append(Path(entry.path))
    elif stat.S_ISREG(info.st_mode):
     total_bytes+=info.st_size
     if total_bytes>MAX_ANALYZER_SOURCE_BYTES: fail("analyzer source exceeds the trusted byte bound")
    else: fail("analyzer source contains a nonordinary entry")
 if entries==0: fail("analyzer source is empty")
 return source
def ident(path:str,mode:str,data:bytes)->dict[str,str]: return {"path":path,"mode":mode,"sha256":digest(data)}
def module_name(path:str)->str:
 name=PurePosixPath(path).name
 return name.removesuffix("".join(PurePosixPath(path).suffixes)) or PurePosixPath(path).stem
def identity_owner(path:str,owner:str|None)->str|None:
 if owner is None:return None
 prefix=module_name(path)+"."
 return owner[len(prefix):] if owner.startswith(prefix) else owner
def rename_pair(b:bytes,c:bytes,capture_root:Path)->bool:
 # Git's fixed similarity threshold is the trust boundary for a cross-path pair, including untracked current content.
 with tempfile.TemporaryDirectory(prefix="rename-",dir=capture_root) as t:
  before=Path(t)/"before";after=Path(t)/"after";before.mkdir();after.mkdir();(before/"old").write_bytes(b);(after/"new").write_bytes(c)
  r=subprocess.run(["git","-c","core.autocrlf=false","-c","diff.renames=true","diff","--no-index",f"--find-renames={RENAME_SIMILARITY}%","--name-status","-z","--no-ext-diff","--",str(before),str(after)],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  if r.returncode not in {0,1}:fail(r.stderr.decode("utf-8","replace").strip() or "git rename detection failed")
  return r.stdout.startswith(b"R")
def current(root:Path)->dict[str,tuple[dict[str,str],bytes]]:
 modes={}
 for x in run(root,"ls-files","--stage","-z").split(b"\0"):
  if x:
   m,n=x.split(b"\t",1); mode,_,stage=m.decode().split()
   if stage=="0":modes[n.decode("utf-8","surrogateescape")]=mode
 names=set()
 for args in (("ls-files","-z","--cached"),("ls-files","-z","--others","--exclude-standard")):
  names|={x.decode("utf-8","surrogateescape") for x in run(root,*args).split(b"\0") if x}
 out={}; folded=set()
 for raw in sorted(names):
  p=canon(raw); low=p.casefold()
  if low in folded: fail("case-insensitive path collision")
  folded.add(low)
  if not supported(p):continue
  f=root.joinpath(*p.split("/"))
  if not f.exists(): continue # tracked deletion is absent current state
  if f.is_symlink() or getattr(f.lstat(),"st_file_attributes",0)&0x400: continue # a nonordinary side is not corpus content
  check_components(root,f,True); b=f.read_bytes(); out[p]=(ident(p,modes.get(p,"100644"),b),b)
 return out
def baseline(root:Path,sha:str)->dict[str,tuple[dict[str,str],bytes]]:
 if len(sha)!=40 or any(c not in "0123456789abcdef" for c in sha):fail("Baseline must be full lowercase SHA")
 run(root,"cat-file","-e",sha+"^{commit}"); out={}; folded=set(); pending=[]
 for x in run(root,"ls-tree","-r","-z",sha).split(b"\0"):
  if not x:continue
  m,n=x.split(b"\t",1);mode,kind,oid=m.decode().split();p=canon(n.decode("utf-8","surrogateescape"));low=p.casefold()
  if low in folded:fail("case-insensitive baseline collision")
  folded.add(low)
  if kind=="blob" and mode in {"100644","100755"} and supported(p):pending.append((p,mode,oid))
 if pending:
  r=subprocess.run(["git","-C",str(root),"cat-file","--batch"],input="".join(f"{oid}\n" for _,_,oid in pending).encode("ascii"),stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  if r.returncode:fail(r.stderr.decode("utf-8","replace").strip() or "git failed")
  buf=r.stdout; pos=0
  for p,mode,oid in pending:
   nl=buf.find(b"\n",pos)
   if nl<0:fail(f"truncated git cat-file header for {p}")
   hdr=buf[pos:nl].decode("ascii","replace").split()
   if len(hdr)!=3 or hdr[1]!="blob":fail(f"unexpected git cat-file header for {p}")
   size=int(hdr[2]); pos=nl+1; b=buf[pos:pos+size]; pos+=size
   if len(b)!=size or pos>=len(buf) or buf[pos:pos+1]!=b"\n":fail(f"truncated git cat-file body for {p}")
   pos+=1; out[p]=(ident(p,mode,b),b)
 return out
# Compare only: private project roots are discovered by Invoke-CodeQualityMetrics.ps1 and passed in
# request["privateProjects"]; each project's corpora join Compare's under its Projects/<Name>/ prefix,
# with its baseline at the merge base of its HEAD and upstream.
def project_prefixed(prefix:str,corpus:dict[str,tuple[dict[str,str],bytes]])->dict[str,tuple[dict[str,str],bytes]]:
 return {prefix+p:(ident(prefix+p,i["mode"],b),b) for p,(i,b) in corpus.items() if not pure_glsl_header(prefix+p)}
def metric(n:float,d:float,app:bool=True)->dict[str,Any]:return {"applicable":bool(app and d!=0),"value":n/d if app and d else None,"numerator":n,"denominator":d}
def metrics(fs:Iterable[dict[str,Any]], lines:Iterable[tuple[str,int]], sloc:dict[str,set[int]], walks:Iterable[dict[str,Any]], cog_mass:float)->dict[str,Any]:
 fs=list(fs); total=sum(len(x) for x in sloc.values()); union=defaultdict(set)
 for p,l in lines:
  if l in sloc.get(p,set()):union[p].add(l)
 excess=sum(max(x["cc"]-1,0) for x in fs); walks=list(walks); comment=sum(x["commentOnly"] for x in walks)
 return {"verbosity":metric(sum(map(len,union.values())),total),"excessDecisions":metric(excess,1 if fs else 0),"commentDensity":metric(comment,comment+sum(x["code"] for x in walks)),"sameNameForwarders":metric(sum(len(x["forwarders"]) for x in walks),1 if fs else 0),"highCogMass":metric(cog_mass,1 if fs else 0)}
def area(p:str)->str:
 x=p.split("/")[:-1]
 if x[:2]==["Engine","Source"]:return "/".join(x[:3]) if len(x)>2 else "Engine/Source"
 if len(x)>=3 and x[0]=="Projects" and x[2]=="Source":return "/".join(x[:4]) if len(x)>3 else "/".join(x[:3])
 if x and x[0] in {"Common","Tools"}:return "/".join(x[:2]) if len(x)>1 else x[0]
 return x[0] if x else "[root]"
def aggregate(fs:list[dict[str,Any]])->dict[str,Any]:
 out={"verbosity":metric(sum(x["metrics"]["verbosity"]["numerator"] for x in fs),sum(x["metrics"]["verbosity"]["denominator"] for x in fs))}
 # Excess decisions, same-name forwarders, and high-cog mass are scope totals, so their denominator tracks function presence rather than file count.
 out["excessDecisions"]=metric(sum(x["metrics"]["excessDecisions"]["numerator"] for x in fs),1 if any(x["metrics"]["excessDecisions"]["denominator"] for x in fs) else 0)
 out["commentDensity"]=metric(sum(x["metrics"]["commentDensity"]["numerator"] for x in fs),sum(x["metrics"]["commentDensity"]["denominator"] for x in fs))
 out["sameNameForwarders"]=metric(sum(x["metrics"]["sameNameForwarders"]["numerator"] for x in fs),1 if any(x["metrics"]["sameNameForwarders"]["denominator"] for x in fs) else 0)
 out["highCogMass"]=metric(sum(x["metrics"]["highCogMass"]["numerator"] for x in fs),1 if any(x["metrics"]["highCogMass"]["denominator"] for x in fs) else 0)
 return out
def area_rows(fs:list[dict[str,Any]])->list[dict[str,Any]]:
 grouped=defaultdict(list)
 for x in fs:grouped[x["area"]].append(x)
 return [{"area":a,"metrics":aggregate(grouped[a])} for a in sorted(grouped)]
def outlier_buckets(files:list[dict[str,Any]],areas:list[dict[str,Any]],corpus_metrics:dict[str,Any])->list[dict[str,Any]]:
 out=[]
 for kind,rows,key in (("file",files,"path"),("area",areas,"area")):
  values=sorted(({"kind":kind,"metric":"verbosity","key":x[key],"delta":x["metrics"]["verbosity"]["value"]-corpus_metrics["verbosity"]["value"]} for x in rows if x["metrics"]["verbosity"]["applicable"] and corpus_metrics["verbosity"]["applicable"] and x["metrics"]["verbosity"]["value"]>corpus_metrics["verbosity"]["value"]),key=lambda x:(-x["delta"],x["key"]))
  out.append({"kind":kind,"metric":"verbosity","items":values[:10],"totalCount":len(values),"truncatedCount":max(0,len(values)-10)})
 return out
def nodes(node:Any,kind:str)->Iterable[Any]:
 if node.type==kind:yield node
 for child in node.children:yield from nodes(child,kind)
def normalized_tree_problem(parsed:Any,source:bytes)->dict[str,int|str]|None:
 root=parsed.native_tree.root_node
 if not root.has_error:return None
 candidates=[];pending=[root]
 while pending:
  node=pending.pop()
  if node.type=="ERROR":candidates.append((node.start_byte,0,"normalized-tree-error"))
  elif node.is_missing:candidates.append((node.start_byte,1,"normalized-tree-missing-node"))
  if node.has_error:pending.extend(node.children)
 if not candidates:return None
 offset,_,code=min(candidates);offset=min(max(offset,0),len(source));line=source.count(b"\n",0,offset)+1;column=offset-(source.rfind(b"\n",0,offset)+1)
 return {"stage":"dispatch-parse","code":code,"line":line,"column":column}
def declarator_name(node:Any)->Any:
 if node.type in {"identifier","field_identifier"}:return node
 child=node.child_by_field_name("declarator")
 if child is not None:return declarator_name(child)
 for child in reversed(node.children):
  if child.type!="parameter_list":
   found=declarator_name(child)
   if found is not None:return found
 return None
def typed_signatures(definitions:Iterable[Any],source:bytes)->dict[tuple[int,str],str|None]:
 out={}
 for definition in definitions:
  declarator=definition.child_by_field_name("declarator")
  if declarator is None:continue
  name=declarator_name(declarator)
  parameters=declarator.child_by_field_name("parameters")
  if name is None or parameters is None:continue
  key=(definition.start_point.row+1,source[name.start_byte:name.end_byte].decode("utf-8","replace"));masked=[];valid=True
  for parameter in parameters.children:
   if "parameter_declaration" not in parameter.type:continue
   parameter_declarator=parameter.child_by_field_name("declarator")
   if parameter_declarator is not None:
    parameter_name=declarator_name(parameter_declarator)
    if parameter_name is None:valid=False;break
    masked.append((parameter_name.start_byte,parameter_name.end_byte))
   default=parameter.child_by_field_name("default_value")
   if default is not None:
    equals=next((child for child in parameter.children if child.type=="="),None)
    if equals is None:valid=False;break
    masked.append((equals.start_byte,parameter.end_byte))
  body=definition.child_by_field_name("body")
  if body is None:valid=False
  if valid:
   tokens=[]
   def leaves(node:Any)->Iterable[Any]:
    if not node.children:yield node
    else:
     for child in node.children:yield from leaves(child)
   for leaf in leaves(definition):
    if leaf.type=="comment" or (body is not None and leaf.start_byte>=body.start_byte) or any(start<=leaf.start_byte<end for start,end in masked):continue
    tokens.append(source[leaf.start_byte:leaf.end_byte].decode("utf-8","replace"))
   value=" ".join(tokens) if tokens else None
  else:value=None
  if key in out:out[key]=None
  else:out[key]=value
 return out
def line_classes(source:bytes,kinds:bytearray)->tuple[int,int]:
 comment=code=0;start=0
 while start<len(source):
  end=source.find(b"\n",start);end=len(source) if end<0 else end
  content_end=end-1 if end>start and source[end-1]==13 else end
  present={kinds[i] for i in range(start,content_end) if source[i] not in b" \t\v\f"}
  if present-{1}:code+=1
  elif present:comment+=1
  start=end+1
 return comment,code
def define_tokens(source:bytes,kinds:bytearray)->list[str]:
 out=[];start=0
 while start<len(source):
  directive=_directive_at(source,kinds,start)
  if directive is None:
   end=source.find(b"\n",start);start=len(source) if end<0 else end+1;continue
  end,next_start,name,_=directive
  if name==b"define":out.extend(x.decode("ascii") for x in IDENTIFIER.findall(bytes(byte if kind==0 else 32 for byte,kind in zip(source[start:end],kinds[start:end]))))
  start=next_start
 return out
def opens_level(node:Any)->bool:
 if node.type!="if_statement":return node.type in LEVEL_NODES
 return not any(child.type=="constexpr" for child in node.children) and node.parent.type!="else_clause"
def nesting_depth(unit:Any)->int:
 best=0;pending=[(child,0) for child in unit.children]
 while pending:
  node,depth=pending.pop()
  if node.type=="function_definition":continue
  depth+=opens_level(node);best=max(best,depth);pending.extend((child,depth) for child in node.children)
 return best
def forwards(body:Any,name:str,text:Any)->bool:
 statements=[child for child in body.named_children if child.type!="comment"]
 if len(statements)!=1 or statements[0].type not in {"return_statement","expression_statement"}:return False
 calls=list(nodes(statements[0],"call_expression"))
 if len(calls)!=1:return False
 callee=calls[0].child_by_field_name("function")
 while callee is not None and callee.type in CALLEE_FIELDS:callee=callee.child_by_field_name(CALLEE_FIELDS[callee.type])
 return callee is not None and callee.type in {"identifier","field_identifier"} and text(callee)==name
def constructor(unit:Any,node:Any,name:str,simple:Any)->bool:
 scope=node.parent.child_by_field_name("scope") if node.parent.type=="qualified_identifier" else None
 if scope is not None and simple(scope)==name:return True
 owner=unit.parent
 while owner is not None and owner.type not in {"class_specifier","struct_specifier","union_specifier"}:owner=owner.parent
 owner_name=None if owner is None else owner.child_by_field_name("name")
 return owner_name is not None and simple(owner_name)==name
def declarator_parameters(node:Any)->Any:
 if node is None:return None
 params=node.child_by_field_name("parameters")
 if params is not None:return params
 child=node.child_by_field_name("declarator")
 if child is not None:return declarator_parameters(child)
 for child in node.named_children:
  found=declarator_parameters(child)
  if found is not None:return found
 return None
def file_walks(rel:str,parsed:Any,raw:bytes,raw_kinds:bytearray)->tuple[dict[str,Any],list[Any],bytes]:
 if b"\r" not in raw or raw.count(b"\r")==raw.count(b"\r\n"):line_src,kinds=raw,raw_kinds
 else:line_src=raw.replace(b"\r\n",b"\n").replace(b"\r",b"\n");kinds=_lex_kinds(line_src)
 comment,code=line_classes(line_src,kinds)
 source=parsed.source.encode("utf-8");found=defaultdict(list);pending=[parsed.native_tree.root_node]
 def text(node:Any)->str:return source[node.start_byte:node.end_byte].decode("utf-8","replace")
 def simple(node:Any)->str:return text(node.child_by_field_name("name") if node.type=="template_type" else node)
 while pending:
  node=pending.pop();pending.extend(node.children)
  if node.type in {"function_definition","function_declarator","identifier","field_identifier","virtual"}:found[node.type].append(node)
 declared=set();virtual=set()
 for declarator in found["function_declarator"]:
  inner=declarator.child_by_field_name("declarator");name=None if inner is None else declarator_name(inner)
  if name is None:continue
  declared.add((name.start_byte,name.end_byte))
  if any(child.type=="virtual_specifier" for child in declarator.children):virtual.add(text(name))
 for keyword in found["virtual"]:
  declarator=keyword.parent.child_by_field_name("declarator");name=None if declarator is None else declarator_name(declarator)
  if name is not None:virtual.add(text(name))
 references=Counter(text(x) for kind in ("identifier","field_identifier") for x in found[kind] if (x.start_byte,x.end_byte) not in declared);references.update(define_tokens(line_src,kinds))
 deep=[];forwarders=[];candidates=[];high_params=[]
 for unit in found["function_definition"]:
  body=unit.child_by_field_name("body");declarator=unit.child_by_field_name("declarator")
  if body is None:continue
  node=None if declarator is None else declarator_name(declarator);destructor=node is not None and node.parent.type=="destructor_name"
  name=None if node is None else text(node.parent if destructor else node);row={"path":rel,"name":name,"startLine":unit.start_point.row+1,"endLine":unit.end_point.row+1}
  depth=nesting_depth(unit)
  if depth>=4:deep.append({**row,"depth":depth})
  if name is not None and forwards(body,name,text):forwarders.append(row)
  if node is not None and not destructor and name not in ENTRY_POINTS and not constructor(unit,node,name,simple):candidates.append(row)
  params=None if declarator is None else declarator_parameters(declarator)
  if params is not None:
   param_count=sum(1 for child in params.children if child.type in PARAM_NODES)
   if param_count>7:high_params.append({**row,"paramCount":param_count})
 return {"commentOnly":comment,"code":code,"deep":deep,"forwarders":forwarders,"candidates":candidates,"highParams":high_params,"references":references,"virtual":virtual},found["function_definition"],source
def ordered(rows:Iterable[dict[str,Any]])->list[dict[str,Any]]:return sorted(rows,key=lambda x:(x["path"],x["startLine"],x["name"] or ""))
def capture(entries:dict[str,tuple[dict[str,str],bytes]],analyzer_source:Path,file_cache:dict[tuple[str,str],dict[str,Any]]|None=None)->dict[str,Any]:
 empty={"verbosity":metric(0,0,False),"excessDecisions":metric(0,0,False),"commentDensity":metric(0,0,False),"sameNameForwarders":metric(0,0,False),"highCogMass":metric(0,0,False)}
 if not entries:return {"corpusManifest":[],"corpusCounts":{"supported":0,"parsed":0,"omitted":0},"skips":[],"corpusMetrics":empty,"files":[],"areas":[],"outliers":[],"cloneGroups":[],"highComplexityFunctions":[],**{k:[] for k in POINTER_LISTS},"_functions":[],"_parsed":set(),"_instances":[],"_failures":[]}
 if str(analyzer_source) not in sys.path:sys.path.insert(0,str(analyzer_source))
 try:
  from scb_check.analysis.clones import detect_clones
  from scb_check.tree_walking.dispatch import DEFAULT_EXTENSION_LANGUAGES,Language,dispatch_parse
  from scb_check.tree_walking.models import SymbolKind
  from scb_check.tree_walking.semantic import _with_unique_generic_function_names
 except Exception as e:fail(f"analyzer import failed: {e}")
 mapping=dict(DEFAULT_EXTENSION_LANGUAGES); mapping[".h"]=(Language.CPP,)
 try:
  pm={}; parsed_files=[]; sloc={}; walks={}; signatures={}; failures=[]
  for rel in sorted(entries):
   entry_ident,b=entries[rel]
   cache_key=(rel,entry_ident["sha256"])
   cached=None if file_cache is None else file_cache.get(cache_key)
   if cached is not None:
    if "failure" in cached:failures.append(cached["failure"]);continue
    parsed=cached["parsed"];pm[parsed.file]=rel;parsed_files.append(parsed)
    sloc[rel]=cached["sloc"];walks[rel]=cached["walked"]
    if cached["sig_failed"]:failures.append({"path":rel,"stage":"signature-extraction","code":"signature-extraction-failure","line":1,"column":0})
    else:signatures[rel]=cached["sigs"]
    continue
   virtual_path=Path("capture",*rel.split("/"))
   try:
    analysis_bytes,raw_kinds=normalize_cpp_bytes_with_kinds(b)
    parsed=dispatch_parse(virtual_path,analysis_bytes.decode("utf-8","replace"),extension_languages=mapping)
   except Exception:
    failure={"path":rel,"stage":"dispatch-parse","code":"dispatch-parse-failure","line":1,"column":0};failures.append(failure)
    if file_cache is not None:file_cache[cache_key]={"failure":failure}
    continue
   try:problem=normalized_tree_problem(parsed,analysis_bytes)
   except Exception:
    failure={"path":rel,"stage":"dispatch-parse","code":"normalized-tree-unavailable","line":1,"column":0};failures.append(failure)
    if file_cache is not None:file_cache[cache_key]={"failure":failure}
    continue
   if problem is not None:
    failure={"path":rel,**problem};failures.append(failure)
    if file_cache is not None:file_cache[cache_key]={"failure":failure}
    continue
   try:walked,func_defs,source_bytes=file_walks(rel,parsed,b,raw_kinds)
   except Exception:
    failure={"path":rel,"stage":"dispatch-parse","code":"normalized-tree-unavailable","line":1,"column":0};failures.append(failure)
    if file_cache is not None:file_cache[cache_key]={"failure":failure}
    continue
   sloc_set=set(parsed.module.sloc_lines);pm[virtual_path]=rel;parsed_files.append(parsed);sloc[rel]=sloc_set;walks[rel]=walked
   sig_failed=False;sigs={}
   try:sigs=typed_signatures(func_defs,source_bytes);signatures[rel]=sigs
   except Exception:sig_failed=True;failures.append({"path":rel,"stage":"signature-extraction","code":"signature-extraction-failure","line":1,"column":0})
   if file_cache is not None:file_cache[cache_key]={"parsed":parsed,"sloc":sloc_set,"walked":walked,"sigs":sigs,"sig_failed":sig_failed}
  parsed_tuple=tuple(parsed_files)
  modules=_with_unique_generic_function_names(tuple(parsed.module for parsed in parsed_tuple))
  symbols_by_qname={symbol.qualified_name:symbol for module in modules for symbol in module.symbols}
  all_functions=(symbol for symbol in symbols_by_qname.values() if symbol.kind in {SymbolKind.FUNCTION,SymbolKind.METHOD})
  clones=detect_clones(parsed_tuple)
 except Exception as e:
  fail(f"analyzer failed: {e}")
 funcs=[]; cog_mass_by_path=defaultdict(float)
 for f in all_functions:
  p=pm.get(f.file)
  if p:
   funcs.append({"path":p,"owner":identity_owner(p,f.owner_qualified_name),"name":f.name,"signature":signatures.get(p,{}).get((f.start_line,f.name)),"startLine":f.start_line,"endLine":f.end_line,"sloc":f.sloc,"cc":f.cyc_complexity,"mass":f.cyc_complexity*math.sqrt(f.sloc),"cog":f.cog_complexity,"cogMass":f.cog_mass()})
   if f.is_high_cog():cog_mass_by_path[p]+=f.cog_mass()
 funcs.sort(key=lambda x:(x["path"],x["startLine"],x["name"]))
 inst=[];seen=set()
 for c in clones:
  p=pm.get(c.file);k=(c.group_hash,p,c.start_line,c.end_line)
  if not p or k in seen:continue
  seen.add(k); norm=entries[p][1].replace(b"\r\n",b"\n").replace(b"\r",b"\n");span=b"".join(norm.splitlines(keepends=True)[c.start_line-1:c.end_line])
  inst.append({"groupHash":c.group_hash,"path":p,"startLine":c.start_line,"endLine":c.end_line,"sloc":sum(i in sloc.get(p,set()) for i in range(c.start_line,c.end_line+1)),"sourceSha256":digest(span),"occurrenceOrdinal":0})
 inst.sort(key=lambda x:(x["groupHash"],x["path"],x["startLine"],x["endLine"])); ordinal=defaultdict(int)
 for x in inst:x["occurrenceOrdinal"],ordinal[x["groupHash"]]=ordinal[x["groupHash"]],ordinal[x["groupHash"]]+1
 lines=((x["path"],i) for x in inst for i in range(x["startLine"],x["endLine"]+1)); cm=metrics(funcs,lines,sloc,walks.values(),sum(cog_mass_by_path[p] for p in sorted(sloc)))
 files=[{"path":p,"area":area(p),"metrics":metrics((x for x in funcs if x["path"]==p),((x["path"],i) for x in inst if x["path"]==p for i in range(x["startLine"],x["endLine"]+1)),{p:sloc[p]},(walks[p],),cog_mass_by_path[p])} for p in sorted(sloc)]
 areas=area_rows(files);out=outlier_buckets(files,areas,cm)
 groups=[{"groupHash":g,"instances":[x for x in inst if x["groupHash"]==g]} for g in sorted(ordinal)]
 references=Counter();virtual=set()
 for x in walks.values():references.update(x["references"]);virtual|=x["virtual"]
 pointers={"longLowComplexityFunctions":[x for x in funcs if x["endLine"]-x["startLine"]+1>100 and x["cc"]<=10],"deepNestingFunctions":ordered(y for x in walks.values() for y in x["deep"]),"sameNameForwarderFunctions":ordered(y for x in walks.values() for y in x["forwarders"]),"uncalledFunctions":ordered(y for x in walks.values() for y in x["candidates"] if references[y["name"]]==0 and y["name"] not in virtual),"highParamCountFunctions":ordered(y for x in walks.values() for y in x["highParams"])}
 return {"corpusManifest":[entries[p][0] for p in sorted(entries)],"corpusCounts":{"supported":len(entries),"parsed":len(sloc),"omitted":len(entries)-len(sloc)},"skips":[{"path":p,"code":"upstream-omitted"} for p in sorted(set(entries)-set(sloc))],"corpusMetrics":cm,"files":files,"areas":areas,"outliers":out,"cloneGroups":groups,"highComplexityFunctions":[x for x in funcs if x["cc"]>10 or x["cog"]>10],**pointers,"_functions":funcs,"_parsed":set(sloc),"_instances":inst,"_failures":failures}
def restrict(v:dict[str,Any],paths:set[str])->dict[str,Any]:
 fs=[x for x in v["files"] if x["path"] in paths]; return {"targetManifest":[x for x in v["corpusManifest"] if x["path"] in paths],"targetCounts":{"supported":len(paths),"parsed":len(v["_parsed"]&paths),"omitted":len(paths-v["_parsed"])},"targetMetrics":aggregate(fs),"targetOutliers":outlier_buckets(fs,area_rows(fs),v["corpusMetrics"]),"_failures":[x for x in v["_failures"] if x["path"] in paths]}
def capture_view(corpus:dict[str,Any],target:dict[str,Any])->dict[str,Any]:
 return {"corpusManifest":corpus["corpusManifest"],"targetManifest":target["targetManifest"],"corpusCounts":corpus["corpusCounts"],"targetCounts":target["targetCounts"],"skips":corpus["skips"],"corpusMetrics":corpus["corpusMetrics"],"targetMetrics":target["targetMetrics"],"files":corpus["files"],"areas":corpus["areas"],"outliers":corpus["outliers"],"targetOutliers":target["targetOutliers"],"cloneGroups":corpus["cloneGroups"],"highComplexityFunctions":corpus["highComplexityFunctions"],**{k:corpus[k] for k in POINTER_LISTS},"_functions":corpus["_functions"],"_parsed":corpus["_parsed"],"_instances":corpus["_instances"],"_targetFailures":target["_failures"]}
def deltas(b:dict[str,Any],c:dict[str,Any],reasons:list[str])->dict[str,Any]:
 out={}
 for n in ("verbosity","excessDecisions","commentDensity","sameNameForwarders","highCogMass"):
  x,y=b[n],c[n]; rs=set(reasons)
  if not x["applicable"]:rs.add("baseline-inapplicable")
  if not y["applicable"]:rs.add("current-inapplicable")
  rs=sorted(rs);app=x["applicable"] and y["applicable"] and not rs
  out[n]={"baseline":x,"current":y,"valueDelta":None if not(x["applicable"]and y["applicable"]) else y["value"]-x["value"],"numeratorDelta":y["numerator"]-x["numerator"],"denominatorDelta":y["denominator"]-x["denominator"],"classification":("regressed" if y["value"]>x["value"] else "improved" if y["value"]<x["value"] else "unchanged") if app else None,"suppressionReasons":rs}
 return out
def clone_key(x:dict[str,Any])->tuple[str,str,int]:return x["groupHash"],x["sourceSha256"],x["sloc"]
def clone_record(key:tuple[str,str,int],baseline:dict[str,Any]|None,current:dict[str,Any]|None)->dict[str,Any]:return {"key":{"groupHash":key[0],"sourceSha256":key[1],"sloc":key[2]},"baseline":baseline,"current":current}
def clone_changes(base:dict[str,Any],cur:dict[str,Any],pairs:list[dict[str,Any]])->tuple[list[Any],list[Any]]:
 target_baseline={pair["baseline"]["path"] for pair in pairs if pair["baseline"] is not None};target_current={pair["current"]["path"] for pair in pairs if pair["current"] is not None};target=[];relevant=set()
 for pair in pairs:
  bp=(pair["baseline"]or{}).get("path");cp=(pair["current"]or{}).get("path")
  bi=sorted((x for x in base["_instances"] if x["path"]==bp),key=lambda x:(x["groupHash"],x["sourceSha256"],x["sloc"],x["startLine"]))
  ci=sorted((x for x in cur["_instances"] if x["path"]==cp),key=lambda x:(x["groupHash"],x["sourceSha256"],x["sloc"],x["startLine"]))
  for key in sorted({clone_key(x) for x in bi+ci}):
   relevant.add(key[0]);left=[x for x in bi if clone_key(x)==key];right=[x for x in ci if clone_key(x)==key]
   for i in range(max(len(left),len(right))):target.append(clone_record(key,left[i] if i<len(left) else None,right[i] if i<len(right) else None))
 external=[]
 for group_hash in sorted(relevant):
  bi=[x for x in base["_instances"] if x["groupHash"]==group_hash and x["path"] not in target_baseline]
  ci=[x for x in cur["_instances"] if x["groupHash"]==group_hash and x["path"] not in target_current]
  left={(clone_key(x),x["path"],x["startLine"],x["endLine"]):x for x in bi};right={(clone_key(x),x["path"],x["startLine"],x["endLine"]):x for x in ci}
  for stable in sorted(set(left)&set(right)):
   key=stable[0];external.append(clone_record(key,left[stable],right[stable]))
 records=target+external
 records.sort(key=lambda x:(x["key"]["groupHash"],x["key"]["sourceSha256"],x["key"]["sloc"],(x["baseline"]or x["current"])["path"],(x["baseline"]or x["current"])["startLine"],(x["baseline"]or x["current"])["endLine"],0 if x["baseline"] is not None else 1,0 if x["current"] is not None else 1))
 groups=[{"groupHash":g,"change":"unchanged" if any(x["groupHash"]==g for x in base["_instances"]) and any(x["groupHash"]==g for x in cur["_instances"]) else "added" if any(x["groupHash"]==g for x in cur["_instances"]) else "removed"} for g in sorted(relevant)]
 return records,groups
def matched_changes(base:dict[str,Any],cur:dict[str,Any],pairs:list[dict[str,Any]])->list[Any]:
 functions=[]
 for pair in pairs:
  bp=(pair["baseline"]or{}).get("path");cp=(pair["current"]or{}).get("path")
  def grouped(xs):
   d=defaultdict(list)
   for x in xs:d[(x["owner"],x["name"],x["signature"])].append(x)
   return d
  bf,cf=grouped([x for x in base["_functions"] if x["path"]==bp]),grouped([x for x in cur["_functions"] if x["path"]==cp])
  overloaded={key[:2] for key in set(bf)|set(cf) if sum(len(v) for k,v in bf.items() if k[:2]==key[:2])+sum(len(v) for k,v in cf.items() if k[:2]==key[:2])>2}
  for key in sorted(set(bf)|set(cf),key=str):
   l,r=bf.get(key,[]),cf.get(key,[])
   if key[2] is None or key[:2] in overloaded or len(l)>1 or len(r)>1:functions.append({"identity":{"owner":key[0],"name":key[1],"signature":key[2]},"ambiguous":True,"baseline":None,"current":None});continue
   a,b=(l[0] if l else None),(r[0] if r else None)
   if (a and a["cc"]>10) or (b and b["cc"]>10):functions.append({"identity":{"owner":key[0],"name":key[1],"signature":key[2]},"ambiguous":False,"baseline":a,"current":b,"deltaCc":None if not a or not b else b["cc"]-a["cc"]})
 return functions
def targets(path:Path)->list[str]:
 try:r=json.loads(path.read_text(encoding="utf-8"))
 except Exception as e:fail(f"invalid targets file: {e}")
 if not isinstance(r,dict) or set(r)!={"schemaVersion","paths"} or r["schemaVersion"]!=TARGETS_SCHEMA or not isinstance(r["paths"],list):fail("targets schema invalid")
 out=[]
 for raw in r["paths"]:
  p=canon(raw)
  if p!=raw:fail("target path must be canonical relative POSIX")
  if out and p<=out[-1]:fail("target paths must be unique and ordinal-sorted")
  out.append(p)
 return out
def derive_pairs(listed:list[str],base:dict[str,tuple[dict[str,str],bytes]],cur:dict[str,tuple[dict[str,str],bytes]],capture_root:Path)->list[dict[str,Any]]:
 for p in listed:
  if pure_glsl_header(p):fail(f"target is not classified as C++ for BrokenEngineExtended: {p}")
  if p not in base and p not in cur:fail(f"target path is in neither the baseline nor the current corpus: {p}")
 pairs=[{"baseline":dict(base[p][0]),"current":dict(cur[p][0])} for p in listed if p in base and p in cur]
 unmatched=[p for p in listed if p in base and p not in cur]
 for cp in [p for p in listed if p in cur and p not in base]:
  # First ascending-ordinal rename match wins and is consumed, so pairing is deterministic.
  bp=next((x for x in unmatched if rename_pair(base[x][1],cur[cp][1],capture_root)),None)
  if bp is not None:unmatched.remove(bp)
  pairs.append({"baseline":None if bp is None else dict(base[bp][0]),"current":dict(cur[cp][0])})
 pairs.extend({"baseline":dict(base[p][0]),"current":None} for p in unmatched)
 pairs.sort(key=lambda pair:tuple((pair[s] or {}).get("path","") for s in ("baseline","current")))
 return pairs
def canonical_tool(tool:dict[str,Any])->dict[str,Any]:
 python=tool["python"]
 return {"adapterVersion":tool["adapterVersion"],"lockSha256":tool["lockSha256"],"python":{"implementation":python["implementation"],"version":python["version"],"architecture":python["architecture"],"executableSha256":python["executableSha256"]},"disableSg":tool["disableSg"]}
def common_metrics(v:dict[str,Any],paths:set[str])->dict[str,Any]:
 fs=[x for x in v["files"] if x["path"] in paths];return aggregate(fs)
def build(q:dict[str,Any])->dict[str,Any]:
 commit=q.get("commit") if q.get("mode")=="Snapshot" else None
 if set(q)!={"mode","repositoryRoot","captureRoot","analyzerSource","tool"}|({"target","scope"}|({"commit"} if "commit" in q else set()) if q.get("mode")=="Snapshot" else {"targets","baseline","privateProjects"}):fail("unknown or missing request field")
 root=Path(q["repositoryRoot"]);cap=Path(q["captureRoot"])
 if not root.is_absolute() or not cap.is_absolute() or not cap.is_dir():fail("invalid capture root")
 check_components(root,cap,False)
 if not isinstance(q["tool"],dict) or set(q["tool"])!={"adapterVersion","lockSha256","python","disableSg"} or q["tool"]["adapterVersion"]!="10":fail("invalid tool identity")
 if not isinstance(q["tool"]["python"],dict) or set(q["tool"]["python"])!={"implementation","version","architecture","executableSha256"}:fail("invalid python identity")
 analyzer_source=validate_analyzer_source(root,q["analyzerSource"])
 # A commit Snapshot reads that commit's blobs, so the working tree is never consulted.
 before=current(root) if commit is None else baseline(root,commit)
 if q["mode"]=="Snapshot":
  target=canon(q["target"]);p=root.joinpath(*target.split("/"))
  if q["scope"]=="Exact" and pure_glsl_header(target):fail(f"target is not classified as C++ for BrokenEngineExtended: {target}")
  if q["scope"]=="Exact": paths={target} if target in before else fail("Exact target not discovered")
  else:
   if commit is not None:
    if run(root,"cat-file","-t",f"{commit}:{target}").strip()!=b"tree":fail("directory target must be a tree in the commit")
   else:
    check_components(root,p,False)
    if not p.is_dir() or p.is_symlink() or getattr(p.lstat(),"st_file_attributes",0)&0x400:fail("directory target must exist and be ordinary")
   prefix=target+"/";paths={x for x in before if x.startswith(prefix) and (q["scope"]=="Recursive" or "/" not in x[len(prefix):])}
  cv=capture(before,analyzer_source);cur=capture_view(cv,restrict(cv,paths));base=None;comparison=None;select={"kind":"snapshot","scope":q["scope"],"target":target,"paths":sorted(paths)}
 elif q["mode"]=="Compare":
  br=baseline(root,q["baseline"])
  if not isinstance(q["privateProjects"],list) or any(not isinstance(p,str) for p in q["privateProjects"]):fail("invalid privateProjects")
  private_projects=[(p.strip("/")+"/",root.joinpath(*p.strip("/").split("/"))) for p in q["privateProjects"]]
  for prefix,proj_root in private_projects:
   if subprocess.run(["git","-C",str(proj_root),"rev-parse","--verify","--quiet","HEAD^{commit}"],stdout=subprocess.PIPE,stderr=subprocess.PIPE).returncode!=0:
    fail(f"Private project repository '{prefix.rstrip('/')}' has no initial commit (unborn HEAD)")
   br|=project_prefixed(prefix,baseline(proj_root,run(proj_root,"merge-base","HEAD","@{upstream}").decode().strip()))
   before|=project_prefixed(prefix,current(proj_root))
  pairs=derive_pairs(targets(Path(q["targets"])),br,before,cap)
  bt={pair["baseline"]["path"] for pair in pairs if pair["baseline"] is not None};ct={pair["current"]["path"] for pair in pairs if pair["current"] is not None}
  file_cache:dict[tuple[str,str],dict[str,Any]]={}
  bv=capture(br,analyzer_source,file_cache);cv_c=capture(before,analyzer_source,file_cache);base=capture_view(bv,restrict(bv,bt));cur=capture_view(cv_c,restrict(cv_c,ct))
  failures=[]
  for side,view in (("baseline",base),("current",cur)):
   failures.extend({"side":side,"path":failure["path"],"stage":failure["stage"],"code":failure["code"],"line":failure["line"],"column":failure["column"]} for failure in view["_targetFailures"])
  failures.sort(key=lambda x:(0 if x["side"]=="baseline" else 1,x["path"],x["line"],x["column"],x["stage"],x["code"]))
  dispatch_failures=[x for x in failures if x["stage"]=="dispatch-parse"]
  if dispatch_failures:raise TargetMetricFailure("target-parse-failure","sanitize the listed target spelling and rerun Compare",dispatch_failures)
  if failures:raise TargetMetricFailure("target-signature-extraction-failure","investigate target signature extraction and rerun Compare",failures)
  context=[{"path":p,"change":"added" if p not in br else "removed" if p not in before else "modified"} for p in sorted(set(br)|set(before)) if p not in bt and p not in ct and br.get(p,(None,))[0]!=before.get(p,(None,))[0]]
  pair_states=[((pair["baseline"]or{}).get("path"),(pair["current"]or{}).get("path")) for pair in pairs]
  logical_membership=any(not bp or not cp for bp,cp in pair_states) or any(x["change"] in {"added","removed"} for x in context)
  parse_change=any((bp in base["_parsed"] if bp else False)!=(cp in cur["_parsed"] if cp else False) for bp,cp in pair_states)
  target_reasons=sorted(set((["context-change"] if context else [])+(["membership-change"] if logical_membership else [])+(["parse-status-change"] if parse_change else [])))
  corpus_reasons=target_reasons
  cohort_pairs=[(bp,cp) for bp,cp in pair_states if bp and cp and bp in base["_parsed"] and cp in cur["_parsed"]]
  cohort_base={bp for bp,_ in cohort_pairs};cohort_current={cp for _,cp in cohort_pairs};cohort_reasons=sorted({"context-change"} if context else set())
  clones,groups=clone_changes(base,cur,pairs);functions=matched_changes(base,cur,pairs)
  comparison={"contextChanges":context,"corpus":deltas(base["corpusMetrics"],cur["corpusMetrics"],corpus_reasons),"target":deltas(base["targetMetrics"],cur["targetMetrics"],target_reasons),"commonParsedCohort":{"baselinePaths":sorted(cohort_base),"currentPaths":sorted(cohort_current),"metrics":deltas(common_metrics(base,cohort_base),common_metrics(cur,cohort_current),cohort_reasons),"suppressionReasons":cohort_reasons},"coverage":{"baseline":{"corpus":base["corpusCounts"],"target":base["targetCounts"]},"current":{"corpus":cur["corpusCounts"],"target":cur["targetCounts"]},"deltas":{"corpus":{k:cur["corpusCounts"][k]-base["corpusCounts"][k] for k in base["corpusCounts"]},"target":{k:cur["targetCounts"][k]-base["targetCounts"][k] for k in base["targetCounts"]}}},"cloneGroups":groups,"cloneInstances":clones,"functions":functions};select={"kind":"manifest","pairs":pairs,"paths":sorted(ct)}
 else:fail("invalid mode")
 if commit is None:
  after=current(root)
  if q["mode"]=="Compare":
   for prefix,proj_root in private_projects:after|=project_prefixed(prefix,current(proj_root))
  if {p:x[0] for p,x in before.items()}!={p:x[0] for p,x in after.items()}:fail("capture drift")
 def pub(v:Any)->Any:return None if v is None else {k:x for k,x in v.items() if not k.startswith("_")}
 return {"schemaVersion":SCHEMA,"mode":q["mode"],"profile":PROFILE,"tool":canonical_tool(q["tool"]),"targetSelection":select,"baseline":pub(base),"current":pub(cur),"comparison":comparison}
def norm(x:Any)->Any:
 if isinstance(x,float):return 0 if round(x,12)==0 else round(x,12)
 if isinstance(x,dict):return {k:norm(v) for k,v in x.items()}
 if isinstance(x,list):return [norm(i) for i in x]
 return x
def main()->int:
 a=argparse.ArgumentParser();a.add_argument("--request",required=True);z=a.parse_args()
 try:
  r=build(json.loads(Path(z.request).read_text(encoding="utf-8")));o={k:norm(r[k]) for k in ("schemaVersion","mode","profile","tool","targetSelection","baseline","current","comparison")};sys.stdout.write(json.dumps(o,separators=(",",":"),ensure_ascii=False,allow_nan=False)+"\n");return 0
 except TargetMetricFailure as e:print(json.dumps({"code":e.code,"message":e.message,"failures":e.failures},separators=(",",":"),ensure_ascii=False,allow_nan=False),file=sys.stderr);return 2
 except (MetricsError,OSError,ValueError,KeyError,TypeError) as e:print("CodeQualityMetrics: "+str(e),file=sys.stderr);return 2
if __name__=="__main__":raise SystemExit(main())
