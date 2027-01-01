/* 保存する値と鍵の、置き場所のフォルダを示す環境変数の名前。
 * 読む NvM_Slot.c・NvM_Key.c・NvM_Lock.c と、読めなかったことを知らせる EcuM_Stored.c が、同じ名前を使う */
#ifndef NVM_FOLDER_H
#define NVM_FOLDER_H

#define NVM_FOLDER ("VECU_NVM_DIR")
#define NVM_KEY_FOLDER ("VECU_KEY_DIR")

#endif
