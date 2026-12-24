"""Очередь движений для NVIDIA Kimodo (kimodo.cpp, процессор). kimodo_gen.py <kmd-generate> <soma.gguf> <Llama-3-Kimodo.gguf> <папка>
Готовое пропускается. Имя → (секунды, описание)."""
import os, subprocess, sys
M = {
 'h_slide2': (3.5, 'A person runs and then does a baseball slide on the floor, then stands up.'),
 'h_sprint': (4, 'A person sprints forward as fast as possible in a straight line with powerful athletic strides.'),
 'h_vault': (4, 'A person runs and vaults over a waist-high obstacle using one hand, then lands and keeps running.'),
 'h_slide': (4, 'A person runs forward, slides on the ground feet first under a low obstacle, then gets up and keeps running.'),
 'h_roll': (3, 'A person running dives into a quick forward parkour roll and stands up running.'),
 'h_climb': (4.5, 'A person jumps up, grabs the top of a tall wall with both hands, climbs over it and drops down on the other side.'),
 'h_walk': (5, 'A tense person walks forward with quick confident steps.'),
 'h_sneak': (6, 'A person sneaks forward stealthily in a low crouch with bent knees.'),
 'h_idle': (6, 'A person stands still, breathing heavily and looking around cautiously.'),
 'h_wallkick': (4, 'A person runs, steps up onto a wall with one foot, pushes off it and lands running.'),
 'h_swing': (2.5, 'A person in a fighting stance swings a baseball bat hard with both hands to strike an enemy.'),
 'h_stab': (2.2, 'A person in a fighting stance quickly stabs forward with a knife in the right hand.'),
 'h_slash': (2.2, 'A person in a fighting stance slashes diagonally with a knife in the right hand.'),
 'h_hurt': (2.2, 'A person gets hit in the chest, staggers back and recovers balance.'),
 'h_death': (4, 'A person gets badly wounded, clutches the stomach, falls to the knees and collapses face down on the ground.'),
 'e_walk1': (6, 'An angry person walks forward slowly and heavily, looking around.'),
 'e_walk2': (6, 'An injured person limps forward slowly.'),
 'e_walk3': (6, 'A person patrols forward with a weapon in the right hand, looking left and right.'),
 'e_run1': (5, 'An angry person runs forward aggressively chasing someone.'),
 'e_run2': (5, 'A crazy person runs forward wildly with waving arms.'),
 'e_idle1': (6, 'An angry person stands breathing heavily and shifts weight from foot to foot.'),
 'e_idle2': (6, 'A crazy person stands twitching and swaying.'),
 'e_search': (7, 'A suspicious person stands and looks around, turning to the left and to the right, searching for someone.'),
 'e_attack1': (2.6, 'A person swings a club overhead with the right hand down onto an enemy in front.'),
 'e_attack2': (2.6, 'A person swings a club horizontally with the right hand at an enemy in front.'),
 'e_hurt': (2.2, 'A person gets punched in the face and staggers.'),
 'e_stagger': (3, 'A person gets hit hard in the head, stumbles backward dizzy and holds the head.'),
 'e_death1': (3.5, 'A person gets shot in the chest, falls backward and lies dead on the back.'),
 'e_death2': (4, 'A person gets hit in the back, falls to the knees and collapses face down, dead.'),
 'd_walk': (6, 'A confident theatrical person walks forward with a swagger.'),
 'd_bow': (4, 'A showman takes a deep theatrical bow and stands up again.'),
 'd_taunt': (5, 'A showman spreads the arms wide greeting the audience and laughs.'),
}
if __name__ == '__main__':
    exe, mo, tx, out = sys.argv[1:5]; seeds = (1, 2); os.makedirs(out, exist_ok=True); p = subprocess.Popen([exe, '--server', mo, tx], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    for s in seeds:
        for k, (sec, txt) in M.items():
            d = os.path.join(out, f'{k}_{s}')
            if os.path.exists(os.path.join(d, 'root_positions.f32')): continue
            f = os.path.join(out, k + '.txt'); open(f, 'w').write(txt); p.stdin.write(f'5\t25\t{s}\t{d}\t{int(sec * 30)}\t{f}\n'); p.stdin.flush(); print(k, s, p.stdout.readline().strip(), flush=True)
