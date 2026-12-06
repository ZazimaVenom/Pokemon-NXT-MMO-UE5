#!/usr/bin/env python3
"""Static cross-file contracts; this is deliberately not an Unreal compilation.

Find missing/duplicate out-of-line UCLASS definitions (including generated RPC
Implementation names), unresolved plugin-local includes, and root UI/controller
member accesses that refer to absent reflected profile/view fields. The scanner
is scoped to this source layout; UHT/compiler/runtime remain required gates.
"""
from __future__ import annotations
import hashlib,json,pathlib,re,sys
ROOT=pathlib.Path(__file__).resolve().parents[1]
SOURCE=ROOT/'Source'
TOKEN=re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')
def clean(text):return TOKEN.sub(lambda m:''.join('\n' if c=='\n' else ' ' for c in m.group()),text)
def end_group(text,start,left='(',right=')'):
 depth=0
 for i in range(start,len(text)):
  if text[i]==left:depth+=1
  elif text[i]==right:
   depth-=1
   if not depth:return i
 raise ValueError('Unbalanced source delimiter')
def macros(text):
 for name in ['UCLASS','USTRUCT','UPROPERTY','UFUNCTION','GENERATED_BODY','GENERATED_UCLASS_BODY']:
  while True:
   match=re.search(r'\b'+name+r'\s*\(',text)
   if not match:break
   start=text.index('(',match.start());end=end_group(text,start);text=text[:match.start()]+' '*(end+1-match.start())+text[end+1:]
 return text

def declarations(text):
 text=macros(clean(text));out={}
 for match in re.finditer(r'\bclass\s+(?:POKEMONNXTRUNTIME_API\s+)?((?:A|U)NXT\w+)\b[^;{]*\{',text):
  name=match[1];start=match.end()-1;body=text[start+1:end_group(text,start,'{','}')];methods=set();pos=0;begin=0
  while pos<len(body):
   if body[pos]=='(':
    pos=end_group(body,pos)+1;continue
   if body[pos]=='{':
    pos=end_group(body,pos,'{','}')+1;begin=pos;continue
   if body[pos]==';':
    statement=re.sub(r'\b(public|private|protected)\s*:',' ',body[begin:pos]);begin=pos+1
    method=re.search(r'\b(\w+)\s*\(',statement)
    if method and '=' not in statement[:method.start()] and method[1] not in ['DECLARE_DELEGATE','DECLARE_MULTICAST_DELEGATE']:
     # Inherited native RPC overrides explicitly declare _Implementation;
     # normalize them exactly like their corresponding definitions below.
     methods.add(method[1].removesuffix('_Implementation'))
   pos+=1
  out[name]=methods
 return out

def definitions(text):
 text=clean(text);found=[]
 for match in re.finditer(r'\b((?:A|U)NXT\w+)::(\w+)\s*\(',text):
  start=text.index('(',match.start());end=end_group(text,start);tail=text[end+1:];body=re.match(r'\s*(?:const\s*)?(?:override\s*)?(?:\:[^{;]*)?\{',tail)
  if body:found.append((match[1],match[2].removesuffix('_Implementation'),re.sub(r'\s+','',text[start:end+1])+('const' if re.match(r'\s*const\b',tail) else '')))
 return found

def main():
 paths=sorted(SOURCE.rglob('*'));files=[p for p in paths if p.suffix in ('.h','.cpp')];all_headers={p.name for p in files if p.suffix=='.h'};decls={};defs={};issues=[]
 for path in files:
  text=path.read_text()
  if path.suffix=='.h':
   for cls,names in declarations(text).items():decls.setdefault(cls,set()).update(names)
  else:
   for cls,name,signature in definitions(text):defs.setdefault((cls,name),[]).append({'file':str(path.relative_to(ROOT)),'signature':signature})
  # UE5.8 JSON keys are shared TCHAR strings. Asking their map to fill an
  # FString array bypasses explicit key conversion and fails compilation.
  for match in re.finditer(r'->Values\s*\.GetKeys\s*\(',clean(text)):
   issues.append({'kind':'legacy_json_getkeys','file':str(path.relative_to(ROOT)),'line':text.count('\n',0,match.start())+1})
  for inc in re.findall(r'^\s*#include\s+"(NXT[^"/]+\.h)"',text,re.M):
   if not inc.endswith('.generated.h') and inc not in all_headers:issues.append({'kind':'missing_local_include','file':str(path.relative_to(ROOT)),'include':inc})
 for cls,names in decls.items():
  for name in sorted(names):
   if (cls,name) not in defs:issues.append({'kind':'missing_method_definition','class':cls,'method':name})
 for (cls,name),where in defs.items():
  signatures=[x['signature'] for x in where]
  if len(set(signatures))!=len(signatures):issues.append({'kind':'duplicate_method_definition','class':cls,'method':name,'files':where})
  # Inline methods are excluded from declaration scan, so only undefined
  # declarations are strict here. A compiler still checks exact signatures.
 types=(SOURCE/'PokemonNXTRuntime/Public/NXTTypes.h').read_text();fields={}
 for match in re.finditer(r'\bstruct\s+POKEMONNXTRUNTIME_API\s+(FNXT\w+)\s*\{',types):
  start=match.end()-1;body=types[start+1:end_group(clean(types),start,'{','}')];names=set()
  for prop in re.finditer(r'UPROPERTY\s*\([^)]*\)\s*([^;]+);',body):
   declaration=prop[1].split('=',1)[0].strip();m=re.search(r'(\w+)\s*$',declaration)
   if m:names.add(m[1])
  fields[match[1]]=names
 bindings={'NXTPlayerController.cpp':{'Profile':'FNXTProfile','ClientProfile':'FNXTProfile','Battle':'FNXTBattleView','ClientBattle':'FNXTBattleView'},'NXTMainWidget.cpp':{'Profile':'FNXTProfile','Battle':'FNXTBattleView'},'NXTMainBattle.cpp':{'Battle':'FNXTBattleView','Mon':'FNXTCreature','Ally':'FNXTCreature'},'NXTBattlePresentationWidget.cpp':{'Snapshot':'FNXTBattleView','View':'FNXTBattleView','Mon':'FNXTCreature','Event':'FNXTBattleAudioEvent'}}
 checked_members=0
 for filename,mapping in bindings.items():
  path=next(p for p in files if p.name==filename);text=clean(path.read_text())
  for variable,typename in mapping.items():
   for member in set(re.findall(r'\b'+variable+r'\.(\w+)',text)):
    checked_members+=1
    if member not in fields.get(typename,set()):issues.append({'kind':'missing_view_member','file':filename,'variable':variable,'type':typename,'member':member})
 digest=hashlib.sha256()
 for path in files:digest.update(str(path.relative_to(ROOT)).encode());digest.update(path.read_bytes())
 result=dict(status='PASS' if not issues else 'FAIL',scope=__doc__,source_sha256=digest.hexdigest(),source_files=len(files),unreal_classes=len(decls),declared_methods=sum(map(len,decls.values())),defined_methods=len(defs),checked_root_members=checked_members,issues=issues)
 report=ROOT/'Docs/native_contracts_check.json';report.write_text(json.dumps(result,indent=2)+'\n');print(f'{result["status"]}: {result["declared_methods"]} declarations, {len(defs)} definitions, {checked_members} root view member contracts; {len(issues)} issues.')
 for item in issues:print(json.dumps(item))
 return bool(issues)
if __name__=='__main__':sys.exit(main())
