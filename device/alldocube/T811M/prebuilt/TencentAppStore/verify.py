"""Offline verification of the pinned Tencent release and its bundled JNI files."""
import argparse,hashlib,shutil,subprocess,tempfile,zipfile
from pathlib import Path
root=Path(__file__).resolve().parent
tree=root.parents[4]
sdk=tree/'prebuilts/sdk/tools/linux'
java=tree/'prebuilts/jdk/jdk21/linux-x86/bin/java'
sha='2623f3bf6963b0d8aacc8f095bd9c82b07ea48fbd080d45c33ab2103599d1a19'
signer='9c286b8beb45a6bc2642e2e52255c7f892573a7d5da7cb4598c419a46e898d36'
def check(c,what):
    if not c:raise SystemExit('Check '+str(what))
def verify_package(path):
    check(hashlib.sha256(path.read_bytes()).hexdigest()==sha,path)
    report=subprocess.check_output([java,'-jar',sdk/'lib/apksigner.jar','verify','--verbose','--print-certs',path],text=True)
    check('Signer #1 certificate SHA-256 digest: '+signer in report.splitlines(),'Tencent signer')
    check('Number of signers: 1' in report.splitlines(),'signer count')
    subprocess.run([sdk/'bin/zipalign','-c','-p','4',path],check=True)
    name=subprocess.check_output([sdk/'bin/aapt','dump','badging',path],text=True).splitlines()[0]
    check("name='com.tencent.android.qqdownloader' versionCode='9322130' versionName='9.3.2'" in name,name)
def verify(path,lib):
    verify_package(path)
    with zipfile.ZipFile(path) as apk:
        so={i.split('/')[-1]:i for i in apk.namelist() if i.startswith('lib/arm64-v8a/') and i.endswith('.so')}
        check(len(so)==37 and set(so)=={p.name for p in lib.glob('*.so')},lib)
        for key,src in so.items():
            check(apk.read(src)==(lib/key).read_bytes(),lib/key)
    print('OK official 9.3.2, original signature, 37 ARM64 libraries:',path)
def prepare(source):
    apk=root/'TencentAppStore.apk'
    dest=root/'jni/arm64'
    for p in (apk,root/'jni'):
        check(not p.exists() and not p.is_symlink(),f'{p} already exists')
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        stage=Path(tmp)
        local=stage/apk.name
        shutil.copyfile(source,local)
        verify_package(local)
        libs=stage/'jni/arm64'
        libs.mkdir(parents=True)
        with zipfile.ZipFile(local) as z:
            for name in z.namelist():
                if name.startswith('lib/arm64-v8a/') and name.endswith('.so'):
                    with (libs/Path(name).name).open('xb') as out:
                        out.write(z.read(name))
        verify(local,libs)
        subprocess.run(['sha256sum','--strict','--quiet','-c',root/'SHA256SUMS'],
                       cwd=stage,check=True)
        # Publish the APK last, so a partial import never activates the module.
        libs.parent.rename(dest.parent)
        local.rename(apk)

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--prepare',type=Path,metavar='APK')
parser.add_argument('--built',action='store_true')
args=parser.parse_args()
if args.prepare:
    prepare(args.prepare)
verify(root/'TencentAppStore.apk',root/'jni/arm64')
if args.built:
    installed=tree/'out/target/product/T811M/product/app/TencentAppStore'
    verify(installed/'TencentAppStore.apk',installed/'lib/arm64')
