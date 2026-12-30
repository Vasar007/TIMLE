#pragma once

#include "Objects/entity.hpp"
#include "Mechanics/data_tables.hpp"
#include "Mechanics/resource_holder.hpp"
#include "Player/player_info.hpp"


class Player final : public Entity 
{
    public:
        enum class State
        {
            Left,
            Right,
            Up,
            Down,
            Jump,
            Idle
        };


    private:
        float _beforeJump;
        float _afterJump;
        float _fallingHeight;

        bool  _isLeft;
        bool  _isRight;
        bool  _needFirstMainDelay;
        bool  _hadFirstMainDelay;
        bool  _needFirstMiniDelay;
        bool  _hadFirstMiniDelay;


    // TODO: move additional support data to PlayerInfo class.
    public:
        float       mStayTimer;
        float       mOnPlatform;
        float       mShootTimer;
        float       mJumpTimer;
        float       mDelayTimer;

        std::size_t mCounter;
        std::size_t mDialogNumber;
        int         mCheckpointContact = 0;
        int         mMaxHitpoints;

        bool        mIsShoot; 
        bool        mCanShoted; 
        bool        mIsJumped;

        bool        mShooted;
        bool        mIsShooting;
        bool        mDoubleJump; 
        bool        mCanDoubleJump; 
        bool        mPressJump;
        bool        mIsRichedEnd;
        bool        mHasStartedFirstMainBoss;
        bool        mHasStartedFirstMiniBoss;
        bool        mGotKey;
        bool        mActivatedGate;
        bool        mHasTeleported;
        bool        mIsStartedDelay;

        State       mState;
    
        PlayerInfo& mPlayerInfo;


    private:
        void control(const float dt);
        void checkCollisionWithMap(float Dx, float Dy, const sf::FloatRect& previous);

        void doDelay(const float dt, bool& flag, bool& checker);


    public:
             Player(const Type::ID id, const TextureHolder& textures, 
                    const FontHolder& fonts, const level& lvl, const float X, 
                    const float Y, const int width, const int height, 
                    PlayerInfo& playerInfo);

        void cancelBossDelay() noexcept;
        void arriveAtDoor(float left, float top) noexcept;
        bool atGolemLanding() const;
        void update(const float dt) override;
#ifdef TIMLE_DEVELOPER
        void teleport(sf::Vector2f position);
#endif
};
