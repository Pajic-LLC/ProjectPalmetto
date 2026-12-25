"""Owner-admitted Mac-only neutral native mechanics receipt. No app or release."""
from __future__ import annotations
import argparse, hashlib, json, os, platform, re, signal, subprocess,time
from pathlib import Path
from trace_check import check,TraceError

REPO=Path(__file__).resolve().parents[2]
HERE=Path(__file__).resolve().parent
# Exact dependencies declared by this reviewed VICE engine baseline. Jolt tag
# v5.6.0 resolved from official jrouwe/JoltPhysics commit metadata.
DEPS=(
    ("JOLTPHYSICS","joltphysics-src","jrouwe/JoltPhysics","e77f175595e64cb44218cc9d9d56fc365ad0e36a"),
    ("MINIAUDIO","miniaudio-src","mackron/miniaudio","f40cf03f80cdb7e741d43e53b7e706e8c1394bcf"),
    ("STB","stb-src","nothings/stb","6b5799bae8a1fe3792691ef4b72ae26434c3e799"),
    ("CGLTF","cgltf-src","jkuhlmann/cgltf","360db1a95480fe102ae9c69b27c5d101167ff5ba"),
)
# cgltf is declared as an annotated tag object SHA, not a commit. Its
# official peeled commit is the immutable checkout identity above. Preserve
# both identities; never accept an arbitrary local tag or replacement revision.
DECLARED_TAGS={"JOLTPHYSICS":"v5.6.0","CGLTF":"bbeb5b0b070ddacddac6852fb72143eb68454937"}
ANNOTATED_TAGS={"CGLTF":DECLARED_TAGS["CGLTF"]}
DEP_DECLARATIONS={
    "JOLTPHYSICS":"engine/rigid_body/CMakeLists.txt",
    "MINIAUDIO":"engine/presentation/CMakeLists.txt",
    "STB":"tools/texture_cooker/CMakeLists.txt",
    "CGLTF":"tools/presentation_cooker/CMakeLists.txt",
}
class Blocked(RuntimeError):pass
def need(value,message):
    if not value:raise Blocked(message)
def sha(path):
    digest=hashlib.sha256()
    with open(path,"rb") as f:
        for data in iter(lambda:f.read(1<<20),b""):digest.update(data)
    return digest.hexdigest()
def git(root,*args):
    return subprocess.check_output(["git","-C",str(root),*args],text=True,timeout=15).strip()
def exact_repo(root,commit,owner_repo):
    need(re.fullmatch(r"[0-9a-f]{40}",commit) and commit!="0"*40,"full exact revision required")
    origin=git(root,"remote","get-url","origin").rstrip("/")
    allowed={f"https://github.com/{owner_repo}",f"https://github.com/{owner_repo}.git",
             f"git@github.com:{owner_repo}.git",f"ssh://git@github.com/{owner_repo}.git"}
    need(origin in allowed,"noncanonical origin")
    need(git(root,"rev-parse","HEAD")==commit,"wrong exact source revision")
    need(not git(root,"status","--porcelain","--untracked-files=all"),"dirty source")
    return {"revision":commit,"tree":git(root,"rev-parse","HEAD^{tree}")}
def verify_dependency_declarations(engine):
    result={}
    for key,_,origin,commit in DEPS:
        path=engine/DEP_DECLARATIONS[key]
        source=path.read_text(encoding="utf-8")
        need(path.is_file() and not path.is_symlink(),"dependency declaration missing")
        matches=re.findall(r"FetchContent_Declare\(\s*"+key+r"\b([^)]*)\)",source,re.IGNORECASE)
        need(len(matches)==1,"changed dependency declaration; review required")
        block=matches[0]
        repo=re.findall(r'\bGIT_REPOSITORY\s+"?([^"\s)]+)',block)
        tag=re.findall(r'\bGIT_TAG\s+"?([^"\s)]+)',block)
        expected=DECLARED_TAGS.get(key,commit)
        need(len(repo)==1 and repo[0].rstrip("/").removesuffix(".git")=="https://github.com/"+origin
             and tag==[expected],"dependency identity changed; review required")
        result[DEP_DECLARATIONS[key]]=sha(path)
    return result
def exact_annotated_tag(location,tag,commit):
    need(re.fullmatch(r"[0-9a-f]{40}",tag) and tag!="0"*40,"full exact annotated tag object required")
    need(git(location,"cat-file","-t",tag)=="tag","declared annotated tag object type mismatch")
    need(git(location,"rev-parse","--verify",tag+"^{commit}")==commit,"declared annotated tag peel mismatch")
    return tag
def dependency_sources(root):
    # Canonicalize the explicit root itself before checking resolved children.
    # macOS aliases /var to /private/var; the containment guard still rejects
    # dependency children that resolve outside the canonical root.
    root=root.resolve(strict=True)
    result={}
    for key,folder,origin,commit in DEPS:
        location=(root/folder).resolve(strict=True)
        need(location.is_relative_to(root),"dependency source escapes explicit root")
        identity=exact_repo(location,commit,origin)
        if key in ANNOTATED_TAGS:
            identity["declared_tag_object"]=exact_annotated_tag(location,ANNOTATED_TAGS[key],commit)
        result[key]={"path":location,"identity":identity}
    return result
def stage_digest(root):
    output={}
    for p in sorted(root.rglob("*")):
        need(not p.is_symlink(),"stage symlink")
        if p.is_file():output[p.relative_to(root).as_posix()]=sha(p)
        else:need(p.is_dir(),"unsupported stage entry")
    need(bool(output),"empty stage")
    return output
def mac_available():
    # Fail closed on unknown memory state. CPU/GPU/user workload admission is
    # separately checked by the exclusive Mac supervisor, never assumed here.
    a=subprocess.check_output(["/usr/bin/memory_pressure","-Q"],text=True,timeout=5)
    m=re.search(r"System-wide memory free percentage:\s*(\d+)%",a)
    p=subprocess.check_output(["/usr/sbin/sysctl","-n","kern.memorystatus_vm_pressure_level"],text=True,timeout=5).strip()
    need(m and p=="1","normal measured physical memory unavailable")
    return int(m.group(1))
def run(command,log,deadline,steps,minimum=None):
    with log.open("xb") as f:
        child=subprocess.Popen([str(x) for x in command],stdout=f,stderr=subprocess.STDOUT,start_new_session=True,
                               env={**os.environ,"GIT_LFS_SKIP_SMUDGE":"1"})
        abort=None
        try:
            while child.poll() is None:
                if time.monotonic()>deadline:
                    abort="exclusive run time budget exceeded";break
                if minimum is not None:
                    try:valid=mac_available()>=minimum
                    except (Blocked,subprocess.SubprocessError,OSError):valid=False
                    if not valid:abort="memory headroom fell during native run";break
                time.sleep(2)
        except BaseException:
            abort="runner interrupted";raise
        finally:
            if child.poll() is None and abort:
                try:os.killpg(child.pid,signal.SIGTERM)
                except ProcessLookupError:pass
                try:child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    try:os.killpg(child.pid,signal.SIGKILL)
                    except ProcessLookupError:pass
                    child.wait(timeout=5)
        code=child.wait()
    steps.append({"step":log.stem,"returncode":code,"log_sha256":sha(log)})
    need(abort is None,abort or "run aborted");need(code==0,"actual native step failed: "+log.stem)
def write_report(path,report):
    with path.open("x") as f:json.dump(report,f,indent=2,sort_keys=True);f.write("\n")
def main():
    import sys
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game-commit",required=True)
    p.add_argument("--engine-source",type=Path,required=True)
    p.add_argument("--engine-commit",required=True)
    p.add_argument("--cmake",type=Path,required=True)
    p.add_argument("--deps-root",type=Path,required=True,help="already provisioned exact Jolt/miniaudio/stb/cgltf checkouts; no fetching")
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--exclusive-admitted",action="store_true",help="actual supervisor authorizes this window; does not bypass memory guard")
    p.add_argument("--budget-seconds",type=int,default=900)
    a=p.parse_args()
    if platform.system()!="Darwin" or not a.exclusive_admitted or not 60<=a.budget_seconds<=1800:
        print("BLOCKED: native Mac exclusive admission required; no run or receipt");return 2
    try:
        engine=a.engine_source.resolve(strict=True)
        cmake=a.cmake.resolve(strict=True)
        dep_root=a.deps_root.resolve(strict=True)
        need(a.out.name not in ("",".","..") and not a.out.is_symlink(),"new private output required")
        out=a.out.parent.resolve(strict=True)/a.out.name
        need(not out.exists() and not out.is_symlink() and out.parent.is_dir(),"new private output required")
        need(not out.is_relative_to(REPO) and not out.is_relative_to(engine) and not out.is_relative_to(dep_root),"output must be outside source and dependency checkouts")
        need(cmake.is_file() and os.access(cmake,os.X_OK),"explicit CMake executable unavailable")
        game_id=exact_repo(REPO,a.game_commit,"Pajic-LLC/ProjectPalmetto")
        engine_id=exact_repo(engine,a.engine_commit,"Pajic-LLC/VICE")
        declarations=verify_dependency_declarations(engine)
        dependencies=dependency_sources(dep_root)
        need(mac_available()>=62,"start memory threshold")
    except (Blocked,OSError,subprocess.SubprocessError) as exc:
        print("BLOCKED: source, exclusive run, or measured memory admission; no build");return 2
    os.umask(0o077);out.mkdir(mode=0o700)
    steps=[];report={"schema":1,"kind":"local-unsigned-neutral-mechanics-diagnostic","status":"BLOCKED",
        "qualified_engine_release":False,"engine_version":None,"playable":False,"engine":engine_id,"game":game_id,
        "platform":{"os":platform.system(),"architecture":platform.machine(),"os_version":platform.release()},
        "native_renderer_tested":False,"native_controller_hardware_tested":False,"radio_program_tested":False,
        "cooked_rig_tested":False,"app_package_tested":False,"actual_steps":steps,
        "cmake_sha256":sha(cmake),"dependency_identities":{key:value["identity"] for key,value in dependencies.items()},"engine_dependency_declaration_sha256":declarations,"native_provenance":"local diagnostic, not hosted or independent attestation"}
    deadline=time.monotonic()+a.budget_seconds
    stage=out/"stage";build=out/"build"
    try:
        run([sys.executable,"-B",REPO/"tools/prototype/stage_neutral.py","--out",stage],out/"01-stage.log",deadline,steps,50)
        role=json.loads((stage/"neutral-role-receipt.json").read_text())
        need(role.get("source_only") is True and role.get("radio_program") is None and role.get("project_uuid")=="a2cdfdf3-6cd6-5b14-ab10-0b71f185f61d","neutral stage identity drift")
        for src,dst in (("trace_wire.hpp","game/palmetto_smoke_wire.hpp"),("pad_provider.hpp","game/palmetto_local_pad_provider.hpp"),("observer.hpp","game/palmetto/palmetto_smoke_observer.hpp")):
            with (stage/dst).open("xb") as dstfile:dstfile.write((HERE/src).read_bytes())
        before=stage_digest(stage);report["stage_source_and_asset_sha256"]=before
        run([cmake,"-S",HERE,"-B",build,"-DCMAKE_BUILD_TYPE=Release",f"-DVICE_SOURCE={engine}",f"-DPALMETTO_STAGE={stage}",
             "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",*[f"-DFETCHCONTENT_SOURCE_DIR_{key}={value['path']}" for key,value in dependencies.items()]],out/"02-configure.log",deadline,steps,50)
        run([cmake,"--build",build,"--target","palmetto_native_trace","--config","Release","--parallel","2"],out/"03-build.log",deadline,steps,50)
        binaries=(build/"trace-paths-Release.txt").read_text().splitlines()
        need(len(binaries)==3,"actual native target paths unavailable")
        driver,module,cooker=[Path(x).resolve(strict=True) for x in binaries]
        need(all(x.is_relative_to(build.resolve()) and x.is_file() for x in (driver,module,cooker)),"actual target path escaped build")
        report["binary_sha256"]={"driver":sha(driver),"module":sha(module),"world_cooker":sha(cooker)}
        cooked=out/"neutral.vworldc"
        run([cooker,"--input",stage/"assets/worlds/neutral.vworld","--output",cooked],out/"04-cooker.log",deadline,steps,50)
        report["cooked_world_sha256"]=sha(cooked)
        traces=[out/f"case-{n}.jsonl" for n in range(5)]
        for n,trace in enumerate(traces):
            run([driver,stage/"palmetto-neutral.viceproj",cooked,module,trace,n,stage],out/f"0{5+n}-trace.log",deadline,steps,50)
        report["trace_contracts"]=check(traces)
        report["trace_sha256"]=[sha(path) for path in traces]
        need(stage_digest(stage)==before,"fixture source/asset drift")
        need(exact_repo(REPO,a.game_commit,"Pajic-LLC/ProjectPalmetto")==game_id,"game source drift")
        need(exact_repo(engine,a.engine_commit,"Pajic-LLC/VICE")==engine_id,"engine source drift")
        need(dependency_sources(dep_root)==dependencies,"dependency source drift")
        need(verify_dependency_declarations(engine)==declarations,"engine dependency declaration drift")
        need(report["binary_sha256"]=={"driver":sha(driver),"module":sha(module),"world_cooker":sha(cooker)} and report["cooked_world_sha256"]==sha(cooked),"actual binaries/world drift")
        report["status"]="ACTUAL_LOCAL_NEUTRAL_MECHANICS_DIAGNOSTIC_PASS"
        report["actual_native_fixed_step"] = True
    except (Blocked,OSError,subprocess.SubprocessError,TraceError,ValueError) as exc:
        # Guard diagnostics and game trace stay in the private output. Do not
        # echo private absolute paths or raw subprocess output in public logs.
        report["failure_type"]=type(exc).__name__
        if isinstance(exc,(Blocked,TraceError)):report["failure_reason"]=str(exc)
        report["actual_native_fixed_step"]=False
    finally:write_report(out/"receipt.json",report)
    print(report["status"]+"; source-only neutral scope, no playable, render, audio or release qualification")
    return 0 if report["status"]=="ACTUAL_LOCAL_NEUTRAL_MECHANICS_DIAGNOSTIC_PASS" else 2
if __name__=="__main__":raise SystemExit(main())
