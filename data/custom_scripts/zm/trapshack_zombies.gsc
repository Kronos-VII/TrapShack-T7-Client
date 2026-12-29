// Counts the zombies left for the info on the screen, and the rules a host can change in TrapShack Settings, Zombies.
// With the settings left alone, the match plays like the original.
#using scripts\codescripts\struct;

#using scripts\shared\callbacks_shared;
#using scripts\shared\flag_shared;
#using scripts\shared\system_shared;
#using scripts\shared\util_shared;
#using scripts\shared\ai\zombie_utility;
#using scripts\zm\_zm_score;

#insert scripts\shared\shared.gsh;

#namespace trapshack_zombies;

REGISTER_SYSTEM("trapshack_zombies", &__init__, undefined)

function __init__()
{
	SetDvar("trapshack_zombiesLeft", -1);
	SetDvar("trapshack_zombieOwnRules", 0);
	callback::on_connect(&fill_magazines);
	level thread run();
}

function run()
{
	level endon("end_game");

	while (!level flag::exists("initial_blackscreen_passed"))
		wait 0.5;
	level flag::wait_till("initial_blackscreen_passed");

	apply_rules();
	count_zombies();
}

function apply_rules()
{
	perks = GetDvarInt("trapshack_zombiePerkLimit");
	points = GetDvarInt("trapshack_zombieExtraPoints");

	// Set this late, as many maps set their own limit while they load
	if (perks > 0)
		level.perk_purchase_limit = perks;
	if (points > 0)
	{
		foreach (player in GetPlayers())
			player zm_score::add_to_player_score(points);
	}
	if (perks > 0 || points > 0)
		SetDvar("trapshack_zombieOwnRules", 1);
}

function count_zombies()
{
	shown = -1;
	while (true)
	{
		left = zombie_utility::get_current_zombie_count();
		if (isdefined(level.zombie_total) && level.zombie_total > 0)
			left += level.zombie_total;
		if (left != shown)
		{
			shown = left;
			SetDvar("trapshack_zombiesLeft", left);
		}
		wait 0.5;
	}
}

// The game only refills the spare ammo
function fill_magazines()
{
	self endon("disconnect");

	while (true)
	{
		self waittill("zmb_max_ammo");
		if (!GetDvarInt("trapshack_zombieMaxAmmoClip"))
			continue;
		WAIT_SERVER_FRAME;
		foreach (weapon in self GetWeaponsListPrimaries())
		{
			self SetWeaponAmmoClip(weapon, weapon.clipSize);
			if (isdefined(weapon.dualWieldWeapon) && weapon.dualWieldWeapon != level.weaponNone)
				self SetWeaponAmmoClip(weapon.dualWieldWeapon, weapon.dualWieldWeapon.clipSize);
		}
	}
}
