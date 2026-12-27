# usage: check_packages.py <package-lock.json>
# Refuses a package that is younger than two weeks, has no digest, runs a script or is not from the registry.
# A package that repairs a known fault of safety may be younger. security_updates.json then names it, as
# {"shiki 4.6.2": "CVE-..."}, after somebody has read that the change repairs the fault and holds no exploit.
import concurrent.futures, datetime, json, pathlib, sys, urllib.parse, urllib.request
SHORTEST_AGE = datetime.timedelta(days=14)
SHORTEST_AGE_OF_A_SECURITY_UPDATE = datetime.timedelta(days=3)
REGISTRY = 'https://registry.npmjs.org/'
now = datetime.datetime.now(datetime.timezone.utc)
security_updates = json.loads(pathlib.Path(__file__).with_name('security_updates.json').read_text())
packages = [(path.split('node_modules/')[-1], p) for path, p in json.load(open(sys.argv[1]))['packages'].items() if path]

def faults(package):
    name, p = package
    with urllib.request.urlopen(REGISTRY + urllib.parse.quote(name, safe='@')) as answer:
        about = json.load(answer)
    age = now - datetime.datetime.fromisoformat(about['time'][p['version']].replace('Z', '+00:00'))
    repairs_a_fault = f'{name} {p["version"]}' in security_updates
    if age < (SHORTEST_AGE_OF_A_SECURITY_UPDATE if repairs_a_fault else SHORTEST_AGE): yield f'it is {age.days} days old'
    if p.get('integrity') != about['versions'][p['version']]['dist'].get('integrity'): yield 'its digest is not the one of the registry'
    if not p.get('resolved', '').startswith(REGISTRY): yield 'it does not come from the registry'
    if p.get('hasInstallScript'): yield 'it runs a script when it is installed'

with concurrent.futures.ThreadPoolExecutor(8) as pool:
    found = [f'{n} {p["version"]}: {fault}' for (n, p), all_of_it in zip(packages, pool.map(lambda x: list(faults(x)), packages)) for fault in all_of_it]
print('\n'.join(found) or f'{len(packages)} packages are old enough')
sys.exit(bool(found))
