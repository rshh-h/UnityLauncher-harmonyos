import json, pathlib
d=json.load(open('generated/abi-catalog.json'))
selected={
'SteamClient020':'CreateSteamPipe BReleaseSteamPipe ConnectToGlobalUser ReleaseUser SetWarningMessageHook RunFrame',
'SteamUser021':'BLoggedOn GetSteamID',
'SteamUtils010':'GetIPCountry GetAppID IsSteamRunningOnSteamDeck',
'STEAMAPPS_INTERFACE_VERSION008':'BIsSubscribedApp BIsDlcInstalled',
'STEAMUSERSTATS_INTERFACE_VERSION012':'RequestCurrentStats GetAchievement GetStat',
'STEAMREMOTESTORAGE_INTERFACE_VERSION016':'GetLocalFileChangeCount IsCloudEnabledForApp IsCloudEnabledForAccount FileExists GetFileSize GetQuota FileRead GetLocalFileChange',
'SteamInput006':'Init RunFrame GetControllerForGamepadIndex GetInputTypeForHandle GetConnectedControllers Shutdown GetSessionInputConfigurationSettings',
}
with open('methods.h','w') as h,open('allowed.inc','w') as a,open('getters.inc','w') as get:
 for x in d['methods']:
  n=x['method'];v=x['interface'];i=x['id'];sig=x['signature']
  if v not in selected:continue
  if v=='SteamClient020' and n.startswith('GetISteam') and 'GameServer' not in n:
   if n!='GetISteamUtils':print('GETTER('+n+')',file=get)
  elif n not in selected[v].split():continue
  if n=='GetStat': n+=('Float' if 'float' in sig else 'Int')
  print('#define M_'+v.split('0')[0].split('_')[0]+'_'+n+' '+str(i)+'u',file=h)
  print('case '+str(i)+'u: // '+v+' '+n,file=a)
  if not n.startswith('GetISteam'):print(v,n,sig)
