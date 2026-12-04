from pathlib import Path
import shutil
root=Path(__file__).resolve().parent.parent
dest=root/'output/native-release-repo'
dest.mkdir(parents=True,exist_ok=True)
for name in ['CMakeLists.txt','LICENSE','THIRD_PARTY_NOTICES.md']:
 shutil.copy2(root/name,dest/name)
for name in ['native','cmake','licenses','.github','scripts']:
 shutil.copytree(root/name,dest/name,dirs_exist_ok=True,ignore=shutil.ignore_patterns('art','__pycache__','.DS_Store'))
for name in ['anton.ttf','oxanium-variable.ttf','OFL-Anton.txt','OFL-Oxanium.txt']:
 p=dest/'website/public/fonts'/name;p.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(root/'website/public/fonts'/name,p)
nam=root/'third_party/NeuralAmpModelerCore'
for name in ['NAM','Dependencies/nlohmann','Dependencies/eigen/Eigen','Dependencies/eigen/unsupported/Eigen']:
 shutil.copytree(nam/name,dest/'third_party/NeuralAmpModelerCore'/name,dirs_exist_ok=True,ignore=shutil.ignore_patterns('.git'))
(dest/'.gitignore').write_text('build/\nartifacts/\nthird_party/JUCE/\n.DS_Store\n')
(dest/'README.md').write_text('# JediPalm native release candidates\n\nPrivate build workspace for Monolith, Lifeblood and Aftermath. Proprietary software. Binary installers only; never publish this repository, source archives, model weights or original art files. Third-party notices are included separately. Historical grants for earlier distributions are unaffected.\n\nJUCE: e18f7f506c0b96f2c738a0bcd7fe6467a5005ad8\nNAMCore: 2563c0fd4cb1f9ce457d89a761738ea15097e1f3\nEigen: bc3b39870ecb690a623a3f49149a358b95c5781d\n')
print(dest)
