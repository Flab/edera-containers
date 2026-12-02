//
// edera - ecs in one preallocated block
//

#ifndef EDERA_BLOCKS_ECS_H
#define EDERA_BLOCKS_ECS_H

#include <cstdint>
#include <limits>
#include <mutex>
#include <shared_mutex>
#include <tuple>
#include <type_traits>
#include <utility>

#include "edera/allocators/blocks_allocator.h"
#include "edera/array/sub_array.h"
#include "edera/hash_table/sub_hstable.h"
#include "edera/ecs/entities.h"


namespace edera{
    namespace ecs{

        namespace detail{
            //how many times T is in TS
            template <typename T, typename... TS>
            struct count_of : std::integral_constant<size_t, (size_t(0) + ... + size_t(std::is_same<T, TS>::value))>{};

            //position of T in TS (T must be there)
            template <typename T, typename... TS>
            struct index_of;

            template <typename T, typename... TS>
            struct index_of<T, T, TS...> : std::integral_constant<size_t, 0>{};

            template <typename T, typename U, typename... TS>
            struct index_of<T, U, TS...> : std::integral_constant<size_t, 1 + index_of<T, TS...>::value>{};
        }//{}


        template <typename... TS>
        class blocks_ecs;




        //=====================================================================================
        //  block_component<T>: the T data of the entities that have it, in blocks of the
        //  blocks_ecs buffer
        //
        //  - three blocks: data (the T values, contiguous: iterate begin()/end() in a
        //    system), list (list[i] = entity that owns data[i]), table (entity -> index)
        //  - owned by its blocks_ecs: get it with ecs.get<T>(), never copied
        //  - capacity fixed by the layout: push() into a full component aborts (check full())
        //  - pop() moves the last element into the hole: indices and pointers change
        //  - T must be trivially relocatable (see edera/memory/relocatable.h); its
        //    destructor runs in pop() and when the blocks_ecs is destroyed
        //  - THREAD SAFETY: see blocks_ecs (push/emplace/pop lock by themselves)
        //=====================================================================================
        template <typename T>
        class block_component
        {
            template <typename...> friend class blocks_ecs;

            using index = uint32_t;

        public:
            using iterator       = T*;
            using const_iterator = const T*;

            //bytes of the three blocks for numof_elements (alignment padding included)
            static size_t calculate_size(size_t numof_elements){
                size_t bytes = blocks_allocator::aligned_size(sub_hstable<index>::calculate_table_size(numof_elements));
                bytes = mem::checked_add(bytes, blocks_allocator::aligned_size(sub_array<entity::id>::calculate_array_size(numof_elements)));
                bytes = mem::checked_add(bytes, blocks_allocator::aligned_size(sub_array<T>::calculate_array_size(numof_elements)));
                if(alignof(T) > EDERA_BLOCK_ALIGNMENT)   //over-aligned T: padding before its block
                    bytes = mem::checked_add(bytes, alignof(T));
                return bytes;
            }//()


        public:
            block_component()  = default;
            ~block_component() = default;   //the sub_arrays destroy the elements


            //==================
            //----PUSH & POP
            //==================
            //nullptr if the entity already has this component (the old value is kept)
            T* push(const T &_data, const entity &_e){ return _emplace(_e, _data); }
            T* push(T &&_data, const entity &_e)     { return _emplace(_e, std::move(_data)); }

            //builds the element in place from the constructor arguments
            template <typename... ARGS>
            T* emplace(const entity &_e, ARGS &&...args){
                return _emplace(_e, std::forward<ARGS>(args)...);
            }//()


            //false if the entity does not have this component
            bool pop(const entity &_e){
                std::unique_lock<std::shared_mutex> lock{*m_ptr_access};
                index *_index = m_table.find(_e.hash_id);
                if(_index == nullptr)
                    return false;

                const size_t i    = *_index;
                const size_t last = m_data.size() - 1;
                if(i != last){
                    //the last element fills the hole: its entity now points here
                    const entity::id last_hash = m_list[last];
                    m_data[i] = std::move(m_data[last]);
                    m_list[i] = last_hash;
                    *m_table.find(last_hash) = index(i);
                }//-

                m_data.pop();
                m_list.pop();
                m_table.remove(_e.hash_id);
                return true;
            }//()


            //==============
            //----FIND
            //==============
            //nullptr if the entity does not have this component
            T* find(const entity &_e){
                const index *_index = m_table.find(_e.hash_id);
                return _index ? &m_data[*_index] : nullptr;
            }//()

            const T* find(const entity &_e)const{
                const index *_index = m_table.find(_e.hash_id);
                return _index ? &m_data[*_index] : nullptr;
            }//()

            bool contains(const entity &_e)const{
                return m_table.contains(_e.hash_id);
            }//()


            //================
            //----GET DATA
            //================
            iterator       begin()      { return m_data.begin(); }
            iterator       end()        { return m_data.end(); }
            const_iterator begin()const { return m_data.begin(); }
            const_iterator end()const   { return m_data.end(); }

            T&       operator [](size_t i)     { return m_data[i]; }
            const T& operator [](size_t i)const{ return m_data[i]; }

            //the entity that owns element i
            entity entity_at(size_t i)const{
                return entity{m_list[i]};
            }//()


            //================
            //----GET INFO
            //================
            size_t size()const    { return m_data.size(); }
            size_t capacity()const{ return m_data.capacity(); }
            bool   empty()const   { return m_data.empty(); }
            bool   full()const    { return m_data.full(); }


        private:
            void _reserve(blocks_allocator &_allocator, size_t numof_elements, std::shared_mutex *_access){
                EDERA_MEM_ASSERT(numof_elements <= std::numeric_limits<index>::max());
                m_table.reserve(_allocator, numof_elements);
                m_list.reserve (_allocator, numof_elements);
                m_data.reserve (_allocator, numof_elements);
                m_ptr_access = _access;
            }//()

            //the data is built first: a throwing constructor leaves the component unchanged
            template <typename... ARGS>
            T* _emplace(const entity &_e, ARGS &&...args){
                std::unique_lock<std::shared_mutex> lock{*m_ptr_access};
                if(m_table.contains(_e.hash_id))
                    return nullptr;
                EDERA_MEM_ASSERT(!m_data.full());
                T &obj = m_data.emplace(std::forward<ARGS>(args)...);
                m_list.push(_e.hash_id);
                m_table.insert(_e.hash_id, index(m_data.size() - 1));   //empty entity (key 0): aborts
                return &obj;
            }//()


        private:
            sub_hstable<index>    m_table;
            sub_array<entity::id> m_list;
            sub_array<T>          m_data;
            std::shared_mutex    *m_ptr_access = nullptr;   //the blocks_ecs lock
        };//[]




        //=====================================================================================
        //  blocks_ecs<TS...>: entities and components TS in ONE block allocated at the start
        //
        //  USE
        //      using game_ecs = blocks_ecs<position, velocity>;
        //      game_ecs::layout l;                 //what you use and how many
        //      l.set_entities(1000);
        //      l.set_component<position>(1000);
        //      l.set_component<velocity>(800);
        //      game_ecs ecs{l};                    //one allocation of l.calculate_size() bytes
        //
        //      entity e = ecs.create_entity("player");
        //      ecs.get<position>().push(position{0, 0}, e);
        //      for(position &p : ecs.get<position>()) ...
        //
        //  MEMORY
        //  - every number is set in the layout: the ecs never allocates again
        //  - create_entity() past set_entities() and push() into a full component abort
        //    (check entities_full(), full())
        //  - every component of TS must get a number > 0 (catches a forgotten set_component)
        //  - get<T>() of a T not in TS does not compile
        //
        //  ENTITIES: names are unique, create_entity() of a name already there returns an
        //  empty entity; destroy_entity() removes only the name: pop its components first
        //
        //  THREAD SAFETY (same model as ecs_manager and blocks_allocator)
        //  - the functions that change the ecs lock it by themselves (exclusive):
        //      create_entity, destroy_entity, block_component::push/emplace/pop
        //  - the other functions do not lock, so they stay fast: while other threads may
        //    change the ecs, hold shared_access() around them (one lock per batch, e.g. a
        //    system update, not per element):
        //        { auto guard = ecs.shared_access();  ...find, iterate, entity_name... }
        //    many threads can hold it at once; the changes wait until all release it.
        //    Pointers from find()/entity_name() stay valid while the guard lives
        //  - never call a changing function while holding shared_access() on the same
        //    thread: deadlock
        //  - shared_access() makes the structure stable, not the values: threads that write
        //    the same element under it need their own lock
        //=====================================================================================
        template <typename... TS>
        class blocks_ecs
        {
            static_assert(sizeof...(TS) > 0, "blocks_ecs: at least one component type");
            static_assert(((detail::count_of<TS, TS...>::value == 1) && ...), "blocks_ecs: each component type only once");

            template <typename T>
            static constexpr size_t _index_of(){
                static_assert(detail::count_of<T, TS...>::value == 1, "blocks_ecs: T is not a component of this ecs");
                return detail::index_of<T, TS...>::value;
            }//()

        public:
            //=====================================================================================
            //  layout: what the ecs uses and how many, set before building it
            //=====================================================================================
            class layout
            {
            public:
                layout& set_entities(size_t numof_entities){
                    m_entities = numof_entities;
                    return *this;
                }//()

                template <typename T>
                layout& set_component(size_t numof_elements){
                    m_components[_index_of<T>()] = numof_elements;
                    return *this;
                }//()

                size_t entities()const{
                    return m_entities;
                }//()

                template <typename T>
                size_t component()const{
                    return m_components[_index_of<T>()];
                }//()

                //bytes of the whole block
                size_t calculate_size()const{
                    size_t bytes = blocks_allocator::aligned_size(sub_hstable<entity::name>::calculate_table_size(m_entities));
                    ((bytes = mem::checked_add(bytes, block_component<TS>::calculate_size(component<TS>()))), ...);
                    return bytes;
                }//()

            private:
                size_t m_entities = 0;
                size_t m_components[sizeof...(TS)] = {};
            };//[]


        public:
            explicit blocks_ecs(const layout &_layout)
                :m_max_entities{_layout.entities()}
            {
                EDERA_MEM_ASSERT(_layout.entities() > 0);
                EDERA_MEM_ASSERT(((_layout.template component<TS>() > 0) && ...));   //every component set
                m_allocator.reserve(_layout.calculate_size());
                m_names.reserve(m_allocator, m_max_entities);
                (get<TS>()._reserve(m_allocator, _layout.template component<TS>(), &m_access), ...);
            }//()

            ~blocks_ecs() = default;   //members destroyed before m_allocator (declared first)

            blocks_ecs(const blocks_ecs &)            = delete;
            blocks_ecs(blocks_ecs &&)                 = delete;
            blocks_ecs &operator=(const blocks_ecs &) = delete;
            blocks_ecs &operator=(blocks_ecs &&)      = delete;


            //shared lock: keeps the ecs as it is (no changes) while the guard lives
            [[nodiscard]] std::shared_lock<std::shared_mutex> shared_access()const{
                return std::shared_lock<std::shared_mutex>(m_access);
            }//()


            //=================
            //-----ENTITIES
            //=================
            //empty entity if the name (or its hash) is already there
            entity create_entity(const char *_name){
                EDERA_MEM_ASSERT(_name != nullptr);
                std::unique_lock<std::shared_mutex> lock{m_access};
                EDERA_MEM_ASSERT(m_names.size() < m_max_entities);   //past layout.set_entities()
                entity e;
                e.hash_id = edera::hash_utils::hash_sdbm(_name);
                if(m_names.insert(e.hash_id, entity::name{_name}) == nullptr)
                    return entity{};
                return e;
            }//()

            //false if the entity is not there; its components are not touched
            bool destroy_entity(const entity &_e){
                std::unique_lock<std::shared_mutex> lock{m_access};
                return m_names.remove(_e.hash_id);   //key 0 (empty entity): false
            }//()

            //nullptr if the entity is not there
            const entity::name* entity_name(const entity &_e)const{
                return m_names.find(_e.hash_id);
            }//()

            bool   contains_entity(const entity &_e)const{ return m_names.contains(_e.hash_id); }
            size_t numof_entities()const                 { return m_names.size(); }
            size_t max_entities()const                   { return m_max_entities; }
            bool   entities_full()const                  { return m_names.size() == m_max_entities; }


            //===================
            //-----COMPONENTS
            //===================
            template <typename T>
            block_component<T>& get(){
                return std::get<_index_of<T>()>(m_components);
            }//()

            template <typename T>
            const block_component<T>& get()const{
                return std::get<_index_of<T>()>(m_components);
            }//()


            //bytes of the whole block
            size_t memory_size()const{
                return m_allocator.capacity();
            }//()


        private:
            blocks_allocator                 m_allocator;      //first: destroyed last
            sub_hstable<entity::name>        m_names;
            std::tuple<block_component<TS>...> m_components;
            mutable std::shared_mutex        m_access;         //exclusive in the changes, shared in shared_access()
            size_t                           m_max_entities;
        };//[]

    }//{}
}//{}

#endif //EDERA_BLOCKS_ECS_H
