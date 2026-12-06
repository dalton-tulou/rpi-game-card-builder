// Configures a copy of circle-stdlib for one Pi model, as its own configure
// script does with our options (--raspberrypi N --prefix P), without what
// that script needs: bash 4 and GNU getopt. Writes libs/circle/Config.mk and
// Config.mk, and configures newlib in build/circle-newlib.
//
//   node tools/configure-stdlib.ts <circle-stdlib copy> <model> <toolchain prefix>
//
// Follows circle-stdlib v21's configure for GCC, 32-bit, no KASan, no libc++,
// no TLS and 4 MB kernels: compare with external/circle-stdlib/configure
// when updating the submodule.

import { spawnSync, type SpawnSyncOptions } from 'node:child_process';
import { existsSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [dirArg, model, prefix] = process.argv.slice(2);
if (!dirArg || !/^[1-4]$/.test(model ?? '') || !prefix) {
	console.error('usage: node configure-stdlib.ts <circle-stdlib copy> <model 1-4> <toolchain prefix>');
	process.exit(1);
}

const top = resolve(dirArg);
const circle = join(top, 'libs/circle');
const newlibBuild = join(top, 'build/circle-newlib');
const newlibInstall = join(top, 'install');
const newlibArch = 'arm-none-circle';
const cc = `${prefix}gcc`;
const cxx = `${prefix}g++`;
const defines = '-DKERNEL_MAX_SIZE=0x400000';

for (const f of ['libs/circle/Rules.mk', 'libs/circle-newlib/README.md'])
	if (!existsSync(join(top, f))) throw new Error(`${f} not found in ${top} (submodules checked out?)`);

/** Runs a program, stops on failure and returns its stdout and stderr */
function run(cmd: string, args: string[], opts: SpawnSyncOptions = {}): { stdout: string; stderr: string } {
	const r = spawnSync(cmd, args, { input: '', encoding: 'utf8', maxBuffer: 64 << 20, ...opts });
	if (r.error) throw new Error(`${cmd}: ${r.error.message}`);
	if (r.status !== 0) throw new Error(`${cmd} ${args.join(' ')} failed (exit ${r.status}):\n${r.stderr ?? ''}`);
	return { stdout: String(r.stdout ?? ''), stderr: String(r.stderr ?? '') };
}

// Circle's Config.mk
writeFileSync(join(circle, 'Config.mk'), [
	`RASPPI = ${model}`,
	`PREFIX = ${prefix}`,
	'FLOAT_ABI = hard',
	'KASAN_ENABLED = 0',
	'STDLIB_SUPPORT = 3',
	`DEFINE += ${defines}`,
	'',
].join('\n'));

// The CPU flags Circle's Rules.mk picks for the model
const rules = run('make', ['-n', '-p', '-f', 'libs/circle/Rules.mk', 'CIRCLEHOME=libs/circle'], { cwd: top }).stdout;
function rulesVar(name: string): string {
	const m = rules.match(new RegExp(`^${name} = (.*)$`, 'm'));
	if (!m) throw new Error(`no ${name} in Circle's Rules.mk`);
	return m[1].trim();
}
const archCpu = rulesVar('ARCHCPU').replace('$(FLOAT_ABI)', 'hard');
const arch = rulesVar('ARCH').replace('$(ARCHCPU)', archCpu);

// The compiler's own headers: stddef.h, and the C++ library's in GCC's order
const stddef = run(cc, ['-print-file-name=include']).stdout.trim();
if (!existsSync(join(stddef, 'stddef.h'))) throw new Error(`no stddef.h in ${stddef}`);
const cxxPaths = run(cxx, ['-v', '-E', '-x', 'c++', '-']).stderr
	.split('\n')
	.filter((l) => /^ \/.*include\/c\+\+/.test(l))
	.map((l) => l.slice(1));
if (cxxPaths.length === 0) throw new Error(`${cxx} names no C++ include paths`);

// newlib, configured for Circle
const target: Record<string, string> = {
	CFLAGS_FOR_TARGET: `${arch} -D__circle__ -DRASPPI=${model} ${defines} -g -Wno-parentheses`,
	CPPFLAGS_FOR_TARGET: `-isystem "${circle}/include" -isystem "${circle}/addon" -isystem "${top}/include"`,
	CC_FOR_TARGET: cc,
	CXX_FOR_TARGET: cxx,
	GCC_FOR_TARGET: cc,
	AR_FOR_TARGET: `${prefix}gcc-ar`,
	AS_FOR_TARGET: `${prefix}gcc-as`,
	LD_FOR_TARGET: `${prefix}gcc-ld`,
	RANLIB_FOR_TARGET: `${prefix}gcc-ranlib`,
	OBJCOPY_FOR_TARGET: `${prefix}gcc-objcopy`,
	OBJDUMP_FOR_TARGET: `${prefix}gcc-objdump`,
};
target.CXXFLAGS_FOR_TARGET = target.CFLAGS_FOR_TARGET;

run(join(top, 'libs/circle-newlib/configure'),
	['--target', newlibArch, '--disable-multilib', '--prefix', newlibInstall, '--enable-newlib-long-time_t'],
	{ cwd: newlibBuild, env: { ...process.env, ...target }, stdio: ['ignore', 'inherit', 'inherit'] });

// circle-stdlib's Config.mk
const isystem = [...cxxPaths, '$(CIRCLE_STDLIB_INSTALL_DIR)/include', stddef].map((p) => `-isystem "${p}"`).join(' ');
writeFileSync(join(top, 'Config.mk'), [
	`CC = ${cc}`,
	`CXX = ${cxx}`,
	`ARCH = ${arch}`,
	`ARCHCPU = ${archCpu}`,
	`TOOLPREFIX = ${prefix}`,
	`NEWLIB_BUILD_DIR = ${newlibBuild}`,
	`NEWLIB_INSTALL_DIR = ${newlibInstall}`,
	'CFLAGS_FOR_TARGET CXXFLAGS_FOR_TARGET CPPFLAGS_FOR_TARGET CC_FOR_TARGET CXX_FOR_TARGET GCC_FOR_TARGET AR_FOR_TARGET AS_FOR_TARGET LD_FOR_TARGET RANLIB_FOR_TARGET OBJCOPY_FOR_TARGET OBJDUMP_FOR_TARGET'
		.split(' ').map((k) => `${k} = ${target[k]}`).join('\n'),
	`NEWLIB_ARCH = ${newlibArch}`,
	'CLANG = 0',
	`CFLAGS += -nostdinc ${isystem}`,
	'DEFINE += -D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L',
	'CIRCLE_STDLIB_CIRCLE_LIBS = \\',
	...['addon/SDCard/libsdcard.a', 'lib/usb/libusb.a', 'lib/input/libinput.a', 'addon/fatfs/libfatfs.a',
		'lib/fs/libfs.a', 'lib/net/libnet.a', 'lib/sched/libsched.a', 'addon/qemu/libqemusupport.a']
		.map((l) => `    $(CIRCLEHOME)/${l} \\`),
	'    $(CIRCLEHOME)/lib/libcircle.a',
	'CIRCLE_STDLIB_INSTALL_DIR = $(NEWLIB_INSTALL_DIR)/$(NEWLIB_ARCH)',
	'CIRCLE_STDLIB_LIBS = \\',
	'    $(CIRCLE_STDLIB_INSTALL_DIR)/lib/libm.a \\',
	'    $(CIRCLE_STDLIB_INSTALL_DIR)/lib/libc.a \\',
	'    $(CIRCLE_STDLIB_INSTALL_DIR)/lib/libcirclenewlib.a \\',
	'    $(CIRCLE_STDLIB_CIRCLE_LIBS)',
	`STDDEF_INCPATH = "${stddef}"`,
	`CIRCLEHOME = ${circle}`,
	`CIRCLE_STDLIB_INCLUDES = -I${top}/include`,
	'',
].join('\n'));

console.log(`circle-stdlib configured for Pi model ${model} in ${top}`);
